# G32S10X Official Documentation (Standardized PDFs)

English | [中文](README.md)

`proj/docs/` is the shared release root for all product series; each series gets its own lowercase subdirectory. This directory is the **G32S10X series** (`proj/docs/g32s10x/`). Future series (for example `g32s10` or `g32s107`) get sibling directories under `proj/docs/` with the same layout, each holding its own volumes and README files.

This directory is the offline, standardized PDF release directory for G32S10X official documentation. Content is synchronized to the latest official documentation tree (`model=49`, `ver=v1.0`) and reorganized to mirror the official sections. Non-manual documentation is split into **nine Chinese and nine English volumes**, published under `Nonmanual/CN/` and `Nonmanual/EN/`. The datasheet and programming manual remain as separate PDFs in their original folders.

## Public documents

### Nonmanual/CN (Chinese)

| Volume | Content | Documents | Pages | Bookmarks |
| --- | --- | ---: | ---: | ---: |
| [01_Preface_CN.pdf](Nonmanual/CN/01_Preface_CN.pdf) | Preface (Notice, Overview) | 2 | 6 | 2 |
| [02_Development_Boards_CN.pdf](Nonmanual/CN/02_Development_Boards_CN.pdf) | Development Boards | 5 | 25 | 10 |
| [03_Getting_Started_CN.pdf](Nonmanual/CN/03_Getting_Started_CN.pdf) | Getting Started | 5 | 14 | 8 |
| [04_AI_Resources_CN.pdf](Nonmanual/CN/04_AI_Resources_CN.pdf) | AI Resources | 4 | 24 | 5 |
| [05_Officially_Supported_Peripherals_CN.pdf](Nonmanual/CN/05_Officially_Supported_Peripherals_CN.pdf) | Officially Supported Peripherals | 10 | 36 | 18 |
| [06_Core_Technical_Metrics_CN.pdf](Nonmanual/CN/06_Core_Technical_Metrics_CN.pdf) | Core Technical Metrics | 24 | 73 | 33 |
| [07_SDK_Documentation_CN.pdf](Nonmanual/CN/07_SDK_Documentation_CN.pdf) | SDK Documentation | 154 | 2,302 | 196 |
| [08_Tools_Guide_CN.pdf](Nonmanual/CN/08_Tools_Guide_CN.pdf) | Tools Guide | 19 | 38 | 26 |
| [09_Third_Party_Components_CN.pdf](Nonmanual/CN/09_Third_Party_Components_CN.pdf) | Third-Party Components | 12 | 25 | 23 |

### Nonmanual/EN (English)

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

Every volume is a standalone PDF: page 1 is the v2 template cover, page 2 starts the section body, and the last page is the legal notice. The Chinese body totals 2,525 pages (2,543 pages including covers and back pages); the English body totals 2,767 pages (2,785 pages including covers and back pages). Every PDF opens with the bookmark panel expanded. `SDK Documentation` remains one volume and keeps its four-level "SDK Documentation → subsection → document" bookmarks internally.

The four PDFs under `Data Sheet/` and `Programming Manual/` are preserved unchanged and are outside the Nonmanual split/cleanup scope:

```text
Data Sheet/G32S10x_DS_V1.1_CN.pdf
Data Sheet/G32S10x_DS_V1.1_EN.pdf
Programming Manual/G32S10_PM_V1.1_CN.pdf
Programming Manual/G32S10_PM_V1.1_EN.pdf
```

## English edition

The official snapshot is Chinese-only (`lang="zh-cn"`, `$.language.all = ["cn"]`). The English edition is produced by `docs-work/g32s10x/tools/docs_pipeline/translate_docs.py`, which translates each included page against the controlled terminology and validates structure, identifiers and punctuation. All 235 included pages pass validation; the 286 datasheet, user-manual and hardware-guide pages are marked `excluded` and are neither translated nor included in the volumes.

English translation uses `docs-work/g32s10x/tools/docs_pipeline/translations/glossary.zh-en.json` as the controlled terminology source. Register names, bit-field names, signal names, API names, code identifiers, numbers, units, HTML tags and anchors remain unchanged, and terminology follows established semiconductor and embedded-systems usage. The EN volumes use English running headers, bookmarks, cover, legal back page and PDF metadata; navigation group titles come from `english_metadata.py` and document titles come from the reviewed translations. The translated source pages live under `docs-work/g32s10x/docs/translations/EN/` and are reproducible internal intermediates.

## Directory layout

The release tree is organized by series. `proj/docs/g32s10x/` currently contains:

```text
proj/docs/
└── g32s10x/
    ├── Data Sheet/                         # Preserved: datasheet (CN/EN)
    ├── Programming Manual/                 # Preserved: programming manual (CN/EN)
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

All documentation work (official snapshots, per-page translations, layout maps, caches, reports, rendering scripts and cover templates) lives in the separate working area outside the repository:

```text
/Users/ingenic/Ingenic/docs-work/
└── g32s10x/
    ├── docs/
    │   ├── .source/current/              # Official HTML, assets and manifests
    │   ├── translations/EN/{pages,meta}/ # 235 EN translations and validation records
    │   ├── build/                        # layout-map, translation-status, pdf-cache, reports
    │   ├── Nonmanual/CN/                 # Build outputs: nine Chinese volumes
    │   └── Nonmanual/EN/                 # Build outputs: nine English volumes
    └── tools/docs_pipeline/              # Sync, translate, render and verify scripts, templates, glossary
```

The release directory contains only the 22 PDFs above and the two README files: four preserved manual PDFs, nine Chinese Nonmanual volumes and nine English Nonmanual volumes. The former two large compendiums have been replaced by these volumes and are no longer retained.

## PDF standard

All public volumes use a consistent A4 layout, CJK/Latin font fallback, running headers and footers, page numbers, heading hierarchy, tables, code blocks, images and captions. Register bit diagrams and field tables are normalized for A4; collapsed command cards are expanded for print; images resolve to the offline source snapshot at render time. The English volumes use English running headers, footers, bookmarks and offline-video notices.

Each volume contains exactly one v2 template cover and one legal back page. The cover does not repeat the model name; the back page is the standard copyright and notice page (localized to English for the EN edition). Every volume is a standalone PDF with its own cover, complete body and legal back page, and opens with the bookmark panel expanded.

The volumes follow official order and combine all 235 documents outside the datasheet, user manual and hardware guide. Bookmarks point to the first page of each document or internal subsection. Official web links use absolute URLs; in-document named destinations are remapped per source document, and undefined legacy anchors are rewritten to absolute official URLs, for example `#direct-update` points to that anchor on the corresponding official page. Each volume is standalone and does not depend on other volumes or per-page PDFs.

Two Bilibili player embeds cannot play offline. The PDFs show a clear offline notice and retain the online link from the same page.

## Reports

The following reports live in the separate working area under `/Users/ingenic/Ingenic/docs-work/g32s10x/docs/build/` and are not committed to the SDK repository:

- `layout-map.json`: document ID, original Chinese title, full breadcrumb, target path and source hash for all 521 source pages; 235 are included in the public volumes and 286 are marked `excluded`.
- `translation-status.json`: 235 ZH pages `source-ready` and 286 `excluded`; 235 EN pages `source-ready` and 286 `excluded`, including expected English paths and source baseline hashes.
- `pdf-report.json`: records 470 internal page tasks (235 ZH + 235 EN) and the 18 public volumes (nine ZH and nine EN), including document count, page count, byte size, bookmark count and cache fingerprint for each volume. `nonManualVolumes` contains the per-volume details; `publication.remainingPdfs` lists the four preserved manuals and 18 volumes, and `onlyExpectedPublic` is `true`.
- `verification-report.json`: independent verification result; currently `passed: true` with all 14 checks passing.
- `.source/current/sync-report.json`: 521/521 pages succeeded; 332 of 334 article resource references downloaded. The two remaining upstream issues are `page.css` returning HTML and `jpege_cache_flow.svg` returning HTML.

## Regenerate

Run from the G32S10X series directory in the separate working area (no need to enter the SDK repository):

```sh
cd /Users/ingenic/Ingenic/docs-work/g32s10x
python3 tools/docs_pipeline/pipeline.py all --allow-degraded-sync
```

After a successful build the pipeline copies only `Nonmanual/CN/*.pdf` and `Nonmanual/EN/*.pdf` to the repository series directory `proj/docs/g32s10x/Nonmanual/`; snapshots, translations, caches, per-page PDFs, internal covers and reports all stay under `docs-work/g32s10x/docs/`. Cleanup is limited to the `Nonmanual/CN` and `Nonmanual/EN` folders and never deletes `Data Sheet` or `Programming Manual`. `--keep-per-page` affects only the working area and never publishes per-page PDFs to the repository.

See `docs-work/g32s10x/tools/docs_pipeline/README.md` for details. A full render (about 470 page tasks for ZH+EN) takes a few minutes; an incremental build with unchanged sources/theme reuses cached pages.
