# mem_mgmt 内存统计组件开发者使用指南（中文）

按模块统计内存分配与释放：登记、计账分配、释放、运行期报告

| 文档信息 | mem_mgmt 开发者使用指南 |
| --- | --- |
| 文档作者 | xfu |
| 编写日期 | 2026-11 |

| 阅读目标：读完本手册后，开发者应能在自己的业务模块中接入 mem_mgmt，实现按模块的分配/释放计账，并在运行期读出当前占用与活跃块列表，能根据报告判断是否存在泄漏。 |
| --- |

## 1. 这份文档解决什么问题

mem_mgmt 是调试分析工具：把每次 malloc/free 记到业务模块名下，用于运行期回答"哪个模块占了多少内存、有没有块一直没还"。它不替代系统堆，只是在堆之上加一层账本。

### 1.1 一页结论

接入顺序（流程图）：

```c
im_mem_mgmt_init()                                     启动时调用一次
        |
        v
id = im_mem_module_register("biz")                     返回模块 id，0 = 失败
        |
        v
keepalive = im_mem_mgmt_malloc(id, "keepalive", 32)    可选：留一块小的保活
        |
        v
p = im_mem_mgmt_malloc(id, "frame", n)  →  使用 p  →  im_mem_mgmt_free(id, p)
        |
        v
im_get_mem_module_list() 遍历模块链表，打印占用与活跃块报告
```

关键规则：

1) 分配出的内存按 cache line 对齐；堆分配失败返回 NULL。

2) 模块名和 stage 名只存指针不拷贝：必须传字符串字面量或静态缓冲区，不能传栈数组。

3) 模块记录随最后一个块一起释放：想让模块全程可见，留一块小的 keepalive 不还。

4) free 时 module_id 与分配时不一致，内存会释放但账不记，表现像泄漏。

5) 与 time_stats 相互独立，可以只开这一个。

## 2. 公共 API 参考

| API | 作用 | 返回值 |
| --- | --- | --- |
| im_mem_mgmt_init() | 清空模块列表，启动时调用一次 | void |
| im_mem_module_register(name) | 注册模块；同名返回同一 id | 模块 id（>=1），0=失败 |
| im_mem_mgmt_malloc(id, stage, size) | 计账分配，cache line 对齐 | 地址 / NULL |
| im_mem_mgmt_free(id, ptr) | 计账释放（id 必须与分配时一致） | void |
| im_get_mem_module_list() | 取模块链表头，用于打印报告 | 链表头指针 |
| im_mem_module_exists(name) | 查询模块是否已注册 | 0=存在，1=不存在 |
| im_mem_mgmt_print_all() | 打印所有模块的标准报告 | void |
| im_mem_mgmt_print_module(name) | 打印指定模块 | 0=成功，-1=名字为空或未注册 |

### 2.1 im_mem_mgmt_malloc / im_mem_mgmt_free

```c
void *im_mem_mgmt_malloc(uint32_t module_id, const char *stage, size_t size);
void  im_mem_mgmt_free(uint32_t module_id, void *ptr);
```

| 参数 | 说明 |
| --- | --- |
| module_id | im_mem_module_register() 返回的 id；free 传错 id 时内存仍会释放，但账目不更新 |
| stage | 本次分配的用途名，只存指针不拷贝，必须是字面量或静态缓冲区 |
| size | 字节数；实际返回的缓冲区按 cache line 对齐 |
| ptr | 必须是 im_mem_mgmt_malloc() 的原始返回值 |

| 关键规则：同一块内存的 malloc 和 free 必须使用同一个 module_id。id 不匹配时指针会被释放，但模块账目不动——current_used 降不下来，看起来就是泄漏。 |
| --- |

### 2.2 运行期报告

组件提供两个打印接口，直接输出标准报告：

```c
void im_mem_mgmt_print_all(void);                       /* 所有已注册模块 */
int  im_mem_mgmt_print_module(const char *module_name); /* 指定模块，0=成功 -1=未注册 */
```

用法：

```c
im_mem_mgmt_print_all();              /* 全部模块 */
im_mem_mgmt_print_module("uranus");   /* 单个模块 */
```

打印不持锁，遍历模块与块链表；应在业务不活跃时调用（例如 shell 命令行）。
模块名不存在时打印 "Module Memory Freed Or Module Name Not Exist" 并返回 -1。

输出形如：

```c
==================Global Memory Statistics===================
Total modules: 1
Total system used: 15 KB | Total system allocated: 15 KB
Total allocations: 5 | Total frees: 0

==============Module Memory Statistics Summary===============
module: mem_mgmt
Total allocated: 15 KB | Current used: 15 KB
Allocation count: 5 | Free count: 0
-------------------------------------------------------------
Name         Addr          Size(KB)     Status
-------------------------------------------------------------
sample-buffer 0x80032680     5           Allocated
sample-buffer 0x800315C0     4           Allocated
sample-buffer 0x80030900     3           Allocated
sample-buffer 0x80030040     2           Allocated
sample-buffer 0x8002FB80     1           Allocated
-------------------------------------------------------------
```

报告字段：

| 字段 | 含义 | 判读 |
| --- | --- | --- |
| module_name / module_id | 模块名与注册时返回的 id | 定位是哪个模块 |
| current_used | 当前占用字节数 | 应随时间回落到 0；只增不减 = 泄漏 |
| total_allocations / total_allocated | 累计分配次数 / 字节数 | 与 current_used 对照看吞吐 |
| total_frees / total_freed | 累计释放次数 / 字节数 | total_freed 当前不累计，恒为 0 |
| first_block → next | 当前未释放块的链表 | 逐块打印 stage、地址、大小，看是谁没还 |

要点：

1) first_block 链表只挂"当前未释放"的块；块释放后从链表摘除。

2) total_freed 当前不累计：释放字节数用 total_allocated - current_used 推算。

3) im_get_mem_module_list() 返回前已放锁：其他任务可能在遍历期间释放它们的最后一块。遍历仅用于打印，不要长期持有模块指针，也不要在遍历中做释放操作。

## 3. 最小可运行接入

```c
#include "mem_mgmt.h"

void biz_mem_demo(void)
{
    uint32_t id;
    void *keepalive;
    void *p;

    im_mem_mgmt_init();                       /* 启动时一次 */

    id = im_mem_module_register("biz");
    if (id == 0U) {
        return;                               /* 注册失败 */
    }

    /* 保活块：模块记录随最后一块一起释放，留一块小的让模块全程可见 */
    keepalive = im_mem_mgmt_malloc(id, "keepalive", 32U);

    p = im_mem_mgmt_malloc(id, "frame", 1024U);
    if (p != NULL) {
        /* 使用 p ... */
        im_mem_mgmt_free(id, p);              /* 与分配同一个 id */
    }
    /* keepalive 常驻不释放 */
}
```

| 模块消失问题：一个模块的全部块都被释放时，模块记录本身也被回收，之后再用旧 id 调 im_mem_mgmt_malloc() 会失败并提示 module id invalid。需要模块全程可见时，保留一个小的 keepalive 块。 |
| --- |

## 4. 编译与示例

```c
tools/imde/bin/imde use-defconfig components/debug_tools/mem_mgmt/examples/defconfigs/mem_mgmt_sample_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=components/debug_tools/mem_mgmt/examples configure --fresh
tools/imde/bin/imde build
```

示例分配 5 块递增大小的缓冲区，打印模块报告和块列表（在释放前打印，因为模块记录随最后一块消失）：

```c
==================Global Memory Statistics===================
Total modules: 1
Total system used: 15 KB | Total system allocated: 15 KB
Total allocations: 5 | Total frees: 0

==============Module Memory Statistics Summary===============
module: mem_mgmt
Total allocated: 15 KB | Current used: 15 KB
Allocation count: 5 | Free count: 0
-------------------------------------------------------------
Name         Addr          Size(KB)     Status
-------------------------------------------------------------
sample-buffer 0x80032680     5           Allocated
sample-buffer 0x800315C0     4           Allocated
sample-buffer 0x80030900     3           Allocated
sample-buffer 0x80030040     2           Allocated
sample-buffer 0x8002FB80     1           Allocated
-------------------------------------------------------------
```

判读：15 KB 与 5 次分配总和一致（1+2+3+4+5 KB）；块列表按分配倒序排列（头插法），地址按 cache line 对齐。

## 5. Shell 命令（可选）

开启 `CONFIG_DEBUG_TOOLS_MEM_MGMT` 时会自动选中 shell 中间件（`CONFIG_MIDDLEWARE_SHELL`），命令随组件一起编译；SDK 在 shell 初始化时自动注册，应用不需要写注册代码：

| 命令 | 动作 |
| --- | --- |
| `mem_mgmt` | 打印所有模块 |
| `mem_mgmt <module>` | 打印指定模块 |
| `mem_mgmt help` | 打印用法 |

未开启 `CONFIG_DEBUG_TOOLS_MEM_MGMT` 时，命令代码不参与编译，固件零开销。

> 不要在应用里重复调用 `im_shell_cmd_mem_mgmt_register()`：同名命令会被拒绝（`IM_ERR_BUSY`），导致整个 shell 初始化失败。

## 6. 问题定位

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| module id invalid | 模块的全部块已释放，模块记录被回收 | 留 keepalive 块，或重新 register |
| used 只增不减 | 有块未释放，或 free 的 id 与分配不一致 | 核对 free 的 id；遍历 first_block 找未还的块 |
| 报告里块名异常 | stage 名传了栈数组等临时指针 | stage 一律用字面量/静态缓冲区 |
| 遍历报告时偶发异常 | 其他任务正在释放其最后一块，模块记录被回收 | 遍历仅用于打印；不要持有模块指针长期使用 |

## 附录 A. 限制

| 项目 | 说明 |
| --- | --- |
| module_name / stage 存储 | 只存指针不拷贝（无长度上限，也无拷贝开销） |
| total_freed | 不累计，用 total_allocated - current_used 推算 |
| 多任务 | 分配/释放计账有锁保护；遍历报告见 2.2 注意事项 |
