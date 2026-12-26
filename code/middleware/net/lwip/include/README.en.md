English | [中文](README.md)
1. The `include` directory contains four configuration files: `lwipopts.h`, `lwipopts_default.h`, `lwipopts_balanced.h`, and `lwipopts_perf.h`. The **effective** configuration is `lwipopts.h`.
2. The current default is the `lwipopts_default.h` configuration.
3. To switch configurations, copy the contents of the desired file into `lwipopts.h` and rebuild.
4. Approximate memory usage and performance of the three configurations:

| Configuration | Static memory (MEMP pool + PBUF pool) | Dynamic memory (MEM heap) | Performance vs. default |
| --- | ---: | ---: | ---: |
| default | ≈ 81 KB | 64 KB (limit) | 1× |
| balanced | ≈ 318 KB | 64 KB (limit) | ≈ 3× |
| perf | ≈ 1.19 MB | 64 KB (limit) | ≈ 4× |
