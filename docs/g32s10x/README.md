# G32S10X 官方文档（标准化 PDF）

[English](README.en.md) | 中文

`proj/docs/` 是全部产品系列的文档发布总目录，每个系列使用一个独立的小写子目录；本目录是其中的 **G32S10X 系列**（`proj/docs/g32s10x/`）。以后新增其他系列（例如 `g32s10`、`g32s107`）时，在 `proj/docs/` 下按同样结构新增同级目录，各自保留自己的分册和 README。

本目录是 G32S10X 官方文档的离线标准化 PDF 发布目录。内容已同步至官网最新目录（`model=49`、`ver=v1.0`），并按官网栏目重新分层。非手册类文档按章节拆成 **中文、英文各 9 份分册**，分别放在 `Nonmanual/CN/` 和 `Nonmanual/EN/`；数据手册和编程手册继续作为独立 PDF 保留在原目录。

## 公开文档

### Nonmanual/CN（中文）

| 分册 | 内容 | 文档数 | 页数 | 书签 |
| --- | --- | ---: | ---: | ---: |
| [01_Preface_CN.pdf](Nonmanual/CN/01_Preface_CN.pdf) | 前情（声明、概述） | 2 | 6 | 2 |
| [02_Development_Boards_CN.pdf](Nonmanual/CN/02_Development_Boards_CN.pdf) | 开发板 | 5 | 25 | 10 |
| [03_Getting_Started_CN.pdf](Nonmanual/CN/03_Getting_Started_CN.pdf) | 快速入门 | 5 | 14 | 8 |
| [04_AI_Resources_CN.pdf](Nonmanual/CN/04_AI_Resources_CN.pdf) | AI 配套资源 | 4 | 24 | 5 |
| [05_Officially_Supported_Peripherals_CN.pdf](Nonmanual/CN/05_Officially_Supported_Peripherals_CN.pdf) | 官方支持外设 | 10 | 36 | 18 |
| [06_Core_Technical_Metrics_CN.pdf](Nonmanual/CN/06_Core_Technical_Metrics_CN.pdf) | 核心技术指标 | 24 | 73 | 33 |
| [07_SDK_Documentation_CN.pdf](Nonmanual/CN/07_SDK_Documentation_CN.pdf) | SDK 文档 | 154 | 2,302 | 196 |
| [08_Tools_Guide_CN.pdf](Nonmanual/CN/08_Tools_Guide_CN.pdf) | 工具指南 | 19 | 38 | 26 |
| [09_Third_Party_Components_CN.pdf](Nonmanual/CN/09_Third_Party_Components_CN.pdf) | 三方组件 | 12 | 25 | 23 |

### Nonmanual/EN（英文）

| Volume | Content | Documents | Pages | Bookmarks |
| --- | --- | ---: | ---: | ---: |
| [01_Preface_EN.pdf](Nonmanual/EN/01_Preface_EN.pdf) | Preface (Notice, Overview) | 2 | 6 | 2 |
| [02_Development_Boards_EN.pdf](Nonmanual/EN/02_Development_Boards_EN.pdf) | Development Boards | 5 | 30 | 10 |
| [03_Getting_Started_EN.pdf](Nonmanual/EN/03_Getting_Started_EN.pdf) | Getting Started | 5 | 14 | 8 |
| [04_AI_Resources_EN.pdf](Nonmanual/EN/04_AI_Resources_EN.pdf) | AI Resources | 4 | 27 | 5 |
| [05_Officially_Supported_Peripherals_EN.pdf](Nonmanual/EN/05_Officially_Supported_Peripherals_EN.pdf) | Officially Supported Peripherals | 10 | 37 | 18 |
| [06_Core_Technical_Metrics_EN.pdf](Nonmanual/EN/06_Core_Technical_Metrics_EN.pdf) | Core Technical Metrics | 24 | 86 | 33 |
| [07_SDK_Documentation_EN.pdf](Nonmanual/EN/07_SDK_Documentation_EN.pdf) | SDK Documentation | 154 | 2,514 | 196 |
| [08_Tools_Guide_EN.pdf](Nonmanual/EN/08_Tools_Guide_EN.pdf) | Tools Guide | 19 | 45 | 26 |
| [09_Third_Party_Components_EN.pdf](Nonmanual/EN/09_Third_Party_Components_EN.pdf) | Third-Party Components | 12 | 26 | 23 |

每份分册都是可独立打开的 PDF：第 1 页为 v2 模板封面，第 2 页开始为对应章节的正文，最后 1 页为版权与声明尾页。中文正文共 2,525 页，含封面和尾页共 2,543 页；英文正文共 2,767 页，含封面和尾页共 2,785 页。每份 PDF 默认展开书签面板；`SDK文档` 仍是一整册，内部保留“SDK 文档 → 子栏目 → 文档”的四级书签。

`Data Sheet/` 和 `Programming Manual/` 下的 4 份 PDF 保持原样，不属于本次 Nonmanual 拆分和清理范围：

```text
Data Sheet/G32S10x_DS_V1.1_CN.pdf
Data Sheet/G32S10x_DS_V1.1_EN.pdf
Programming Manual/G32S10_PM_V1.1_CN.pdf
Programming Manual/G32S10_PM_V1.1_EN.pdf
```

## EN 版本

官网快照只有中文（`lang="zh-cn"`、`$.language.all = ["cn"]`）。英文版由独立工作区的 `docs-work/g32s10x/tools/docs_pipeline/translate_docs.py` 按统一术语表逐页翻译，并经结构、标识符与标点校验后生成。235 篇纳入分册的页面全部通过校验；数据手册、用户手册和硬件指南共 286 篇标记为 `excluded`，不参与翻译与分册。

英文翻译使用 `docs-work/g32s10x/tools/docs_pipeline/translations/glossary.zh-en.json` 作为统一术语表，要求保留寄存器名、位域名、信号名、API 名、代码标识、数字、单位、HTML 标签和锚点不变，并采用半导体与嵌入式领域的专业术语。英文分册的页眉、书签、封面、尾页和 PDF 元数据均为英文；章节书签使用 `english_metadata.py` 中的英文导航词表，文档书签取自译文标题。译文源文件保存在 `docs-work/g32s10x/docs/translations/EN/`，属于可重新生成的内部产物。

## 目录结构

仓库发布目录按系列分层，`proj/docs/g32s10x/` 当前结构如下：

```text
proj/docs/
└── g32s10x/
    ├── Data Sheet/                         # 保留：数据手册（CN/EN）
    ├── Programming Manual/                 # 保留：编程手册（CN/EN）
    ├── Nonmanual/
    │   ├── CN/
    │   │   ├── 01_Preface_CN.pdf
    │   │   ├── 02_Development_Boards_CN.pdf
    │   │   ├── 03_Getting_Started_CN.pdf
    │   │   ├── 04_AI_Resources_CN.pdf
    │   │   ├── 05_Officially_Supported_Peripherals_CN.pdf
    │   │   ├── 06_Core_Technical_Metrics_CN.pdf
    │   │   ├── 07_SDK_Documentation_CN.pdf
    │   │   ├── 08_Tools_Guide_CN.pdf
    │   │   └── 09_Third_Party_Components_CN.pdf
    │   └── EN/
    │       ├── 01_Preface_EN.pdf
    │       ├── 02_Development_Boards_EN.pdf
    │       ├── 03_Getting_Started_EN.pdf
    │       ├── 04_AI_Resources_EN.pdf
    │       ├── 05_Officially_Supported_Peripherals_EN.pdf
    │       ├── 06_Core_Technical_Metrics_EN.pdf
    │       ├── 07_SDK_Documentation_EN.pdf
    │       ├── 08_Tools_Guide_EN.pdf
    │       └── 09_Third_Party_Components_EN.pdf
    ├── README.md
    └── README.en.md
```

全部文档工作（官网快照、逐页译文、目录映射、缓存、报告、渲染脚本与封面模板）位于仓库之外的独立工作区：

```text
/Users/ingenic/Ingenic/docs-work/
└── g32s10x/
    ├── docs/
    │   ├── .source/current/              # 官网原始 HTML、资源与清单
    │   ├── translations/EN/{pages,meta}/ # 235 篇英文译文与校验记录
    │   ├── build/                        # layout-map、translation-status、pdf-cache、报告
    │   ├── Nonmanual/CN/                 # 9 份中文分册的构建产物
    │   └── Nonmanual/EN/                 # 9 份英文分册的构建产物
    └── tools/docs_pipeline/              # 同步、翻译、渲染、验收脚本与模板/术语表
```

发布目录只保留以上 22 份 PDF 和两个 README：4 份保留的手册 PDF、9 份中文 Nonmanual 分册、9 份英文 Nonmanual 分册。原来的两本大合订本已由分册替换，不再保留。

## PDF 规范

所有公开分册使用统一的 A4 版式、中英文字体回退、页眉页脚、页码、标题层级、表格、代码块、图片与图注。寄存器位图和字段表已针对 A4 重新排版；命令卡片中的折叠内容已展开；图片均引用离线快照，渲染不依赖官网在线图片。英文分册使用英文页眉、页脚、书签和离线视频提示。

每份分册只保留 1 张 v2 模板封面和 1 张版权尾页。封面不会重复堆叠型号；尾页为统一的版权与声明页（EN 版为英文版权声明）。每个分册均包含封面、完整正文和版权尾页，打开时默认展开书签面板。

分册按官网顺序拼接数据手册、用户手册和硬件指南之外的全部 235 篇文档。每个分册的书签指向对应文档或内部子栏目的起始页；官网在线链接使用绝对 URL，文档内命名跳转按来源文档重新映射；源页面中未定义的旧锚点改为官网绝对链接，例如 `#direct-update` 指向对应官网页面的该锚点。各分册均可单独离线打开，不依赖其他分册或分篇 PDF。

外部视频（2 处 Bilibili 播放器）无法离线播放，PDF 中显示明确的离线提示，并保留同页的在线链接。

## 清单与报告

以下报告均位于独立工作区 `/Users/ingenic/Ingenic/docs-work/g32s10x/docs/build/`，不随 SDK 仓库提交：

- `layout-map.json`：521 篇源页面的 ID、中文标题、完整面包屑、目标路径与原始哈希；其中 235 篇纳入公开分册，286 篇标记为 `excluded`。
- `translation-status.json`：ZH 235 篇 `source-ready`、286 篇 `excluded`；EN 235 篇 `source-ready`、286 篇 `excluded`，含每篇英文目标路径和翻译基线哈希。
- `pdf-report.json`：记录 470 个内部页面任务（ZH 235 + EN 235）以及 18 份公开分册（中文 9 份、英文 9 份），并记录每份分册的文档数、页数、字节数、书签和缓存指纹。`nonManualVolumes` 为分册明细；`publication.remainingPdfs` 列出 4 份保留手册和 18 份分册，`onlyExpectedPublic` 为 `true`。
- `verification-report.json`：独立验收结果，当前为 `passed: true`，14 项检查全部通过。
- `.source/current/sync-report.json`：521/521 页面成功；334 个正文资源引用中 332 个下载成功，剩余 2 个为官网上游问题（`page.css` 返回 HTML、`jpege_cache_flow.svg` 链接返回 HTML）。

## 重新生成

在独立工作区的 G32S10X 系列目录执行（不再需要进入 SDK 仓库）：

```sh
cd /Users/ingenic/Ingenic/docs-work/g32s10x
python3 tools/docs_pipeline/pipeline.py all --allow-degraded-sync
```

构建完成后，流水线只把 `Nonmanual/CN/*.pdf` 与 `Nonmanual/EN/*.pdf` 复制到仓库系列目录 `proj/docs/g32s10x/Nonmanual/`；官网快照、译文、缓存、分篇 PDF、内部封面和报告都留在 `docs-work/g32s10x/docs/`。清理只作用于 `Nonmanual/CN`、`Nonmanual/EN` 两个目录，不会删除 `Data Sheet` 或 `Programming Manual`。调试时 `--keep-per-page` 只会影响工作区，不会把分篇 PDF 发布到仓库。

流水线说明见工作区内的 `docs-work/g32s10x/tools/docs_pipeline/README.md`。全量渲染较慢（ZH+EN 约 470 个页面任务，约数分钟）；源和主题未变化时增量构建可复用缓存。
