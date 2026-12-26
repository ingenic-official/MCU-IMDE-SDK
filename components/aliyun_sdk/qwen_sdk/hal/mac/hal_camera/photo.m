#import "photo.h"
#import <AVFoundation/AVFoundation.h>
#import <CoreImage/CoreImage.h>
#import <AppKit/AppKit.h>
#include <string.h> // For strdup

/* 全局持有，防止 ARC 提前释放 */
static AVCaptureSession          *gSession;
static AVCaptureVideoDataOutput  *gOutput;
static id gDelegate;
static dispatch_queue_t gFrameQueue;

#pragma mark - 帧抓取委托

// 该委托用于抓取、压缩并编码一帧图像
@interface FrameGrabber : NSObject <AVCaptureVideoDataOutputSampleBufferDelegate>
@property NSData *imgData;
@property unsigned int maxSizeInBytes;            // 新增：最大字节数限制
@property dispatch_semaphore_t sem;
@property BOOL saved;
@property NSInteger frameCounter;
@end

@implementation FrameGrabber
- (void)captureOutput:(AVCaptureOutput *)o
 didOutputSampleBuffer:(CMSampleBufferRef)buf
        fromConnection:(AVCaptureConnection *)con
{
    // self.frameCounter++;
    // if (self.frameCounter < 30) {
    //     return;
    // }

    if (self.saved) return;
    self.saved = YES;

    CVImageBufferRef img = CMSampleBufferGetImageBuffer(buf);
    CIImage *ci = [CIImage imageWithCVImageBuffer:img];

    NSCIImageRep *rep = [NSCIImageRep imageRepWithCIImage:ci];
    NSImage *nsimg   = [[NSImage alloc] initWithSize:rep.size];
    [nsimg addRepresentation:rep];

    NSBitmapImageRep *bmp =
        [[NSBitmapImageRep alloc] initWithData:[nsimg TIFFRepresentation]];

    // --- 修改核心：动态压缩 ---
    float compression = 1.0; // 从最高质量开始
    // 循环降低压缩质量，直到图像数据大小符合要求
    while (compression > 0.0) {
        self.imgData = [bmp representationUsingType:NSBitmapImageFileTypeJPEG
                                      properties:@{NSImageCompressionFactor:@(compression)}];
        if (self.imgData && self.imgData.length <= self.maxSizeInBytes) {
            break; // 找到满足大小的压缩率
        }
        compression -= 0.1; // 降低质量
    }

    // 如果最终仍不满足或压缩失败，则 jpegData 为 nil 或过大
    if (self.imgData.length <= self.maxSizeInBytes) {
    }
    // ----------------------------------------

    dispatch_semaphore_signal(self.sem); // 通知主线程完成
}
@end

#pragma mark - C 接口实现

// open_camera() 和 close_camera() 函数保持不变
int open_camera(void)
{
    // ... 代码与之前完全相同 ...
    if (gSession && gSession.isRunning) { return 0; }
    @autoreleasepool {
        if ([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeVideo] != AVAuthorizationStatusAuthorized) {
            dispatch_semaphore_t auth_sem = dispatch_semaphore_create(0);
            [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo completionHandler:^(__unused BOOL granted) {
                dispatch_semaphore_signal(auth_sem);
            }];
            dispatch_semaphore_wait(auth_sem, DISPATCH_TIME_FOREVER);
        }
        if ([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeVideo] != AVAuthorizationStatusAuthorized) {
            fprintf(stderr, "相机权限被拒绝。\n");
            return -1;
        }
        AVCaptureDevice *cam = [AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeVideo];
        if (!cam) { fprintf(stderr, "未找到摄像头设备。\n"); return -2; }
        NSError *error = nil;
        AVCaptureDeviceInput *input = [AVCaptureDeviceInput deviceInputWithDevice:cam error:&error];
        if (!input) { fprintf(stderr, "创建摄像头输入失败: %s\n", error.localizedDescription.UTF8String); return -3; }
        gOutput = [AVCaptureVideoDataOutput new];
        gOutput.videoSettings = @{(id)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA)};
        gSession = [AVCaptureSession new];
        [gSession beginConfiguration];
        gSession.sessionPreset = AVCaptureSessionPresetPhoto;
        if ([gSession canAddInput:input]) [gSession addInput:input]; else { [gSession commitConfiguration]; return -4; }
        if ([gSession canAddOutput:gOutput]) [gSession addOutput:gOutput]; else { [gSession commitConfiguration]; return -5; }
        [gSession commitConfiguration];
        gFrameQueue = dispatch_queue_create("frame.grab.queue", DISPATCH_QUEUE_SERIAL);
        [gSession startRunning];
        fprintf(stderr, "gSession is %p\n", gSession);
    }
    return 0;
}

int close_camera(void)
{
    // ... 代码与之前完全相同 ...
    if (gSession) {
        fprintf(stderr, "isRunning %d\n", gSession.isRunning);
        if (gSession.isRunning) { [gSession stopRunning]; }
        gSession = nil; gOutput = nil; gDelegate = nil; gFrameQueue = nil;
    }
    return 0;
}

// 修改 take_photo 函数以返回 Base64 字符串
int take_photo(char *buffer, unsigned int *buffer_size)
{
    if (!gSession) {
        fprintf(stderr, "摄像头未初始化，请先调用 open_camera()。\n");
        return -1;
    }

    if (buffer == NULL) {
        fprintf(stderr, "no buffer\n");
        return -2; // 无效的输出指针
    }

    @autoreleasepool {
        FrameGrabber *grabber = [FrameGrabber new];
        grabber.sem = dispatch_semaphore_create(0);
        grabber.maxSizeInBytes = *buffer_size;
        gDelegate = grabber;

        [gOutput setSampleBufferDelegate:grabber queue:gFrameQueue];

        dispatch_semaphore_wait(grabber.sem, DISPATCH_TIME_FOREVER);

        [gOutput setSampleBufferDelegate:nil queue:nil];

        // 检查是否成功生成了 img
        if (grabber.imgData && grabber.imgData.length <= *buffer_size) {
            // 复制image到buffer
            memcpy(buffer, grabber.imgData.bytes, grabber.imgData.length);
            *buffer_size = grabber.imgData.length;
            // fprintf(stderr, "get image [%zu]\n", grabber.imgData.length);
        } else {
            fprintf(stderr, "无法生成小于 %u 的图像。\n", *buffer_size);
            gDelegate = nil;
            return -3; // 无法满足大小要求
        }
        
        gDelegate = nil;
    }
    return 0;
}
