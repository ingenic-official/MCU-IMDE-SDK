[English](README.en.md) | 中文

1. 当前include下存在lwipopts.h lwipopts_default.h lwipopts_balanced.h lwipopts_perf.h 四份配置文件，*实际生效*的配置是*lwipopts.h*;
2. 当前默认使用*lwipopts_default.h*配置；
3. 需要更换配置时，直接将需要的配置文件内容复制到lwipopts后编译即可生效；
4. 三份配置的内存占用及性能大致如下：
配置	          静态内存（MEMP池+PBUF池）	动态内存（MEM堆）	性能相对 default
default	          ≈ 81 KB	              64 KB（上限）	      1×
balanced	      ≈ 318 KB	              64 KB（上限）	      ≈ 3×
perf	          ≈ 1.19 MB	              64 KB（上限）	      ≈ 4×
