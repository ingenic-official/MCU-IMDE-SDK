# 天气与时间：离线城市和天气查询

点首页天气卡进入详情页。横屏点右上角的城市按钮，选中区县或点「选用本市」后立即保存；
竖屏仍通过「天气设置」选城，再点「保存」。「清除城市」只清除城市；「取消」不写入。
直辖市直接列区县，省直辖县级单位直接列在省下。

横屏详情左侧显示当前温度、天气状况、体感温度和湿度；
右侧显示「现在」和最多五个后续时段，以及今天、明天、后天的天气和最低、最高温。
时段按 wttr.in 返回的三小时间隔显示，缺数据的格子显示 `--`。
当前天气、分时预报和逐日预报统一使用 wttr.in，无需账号或 API Key。
天气后台订阅 Wi-Fi 的 `GOT_IP` 通知（已连接且分配到 IPv4），启动时额外补查一次当前状态，
避免漏掉订阅前已发生的通知。首次联网或重连后至少等待 3 秒再请求。IP 就绪不代表外网可达。
Wi-Fi 回调只投递通知，不等待结果。3 秒稳定期和下次刷新共用一个 FreeRTOS 单次定时器；
无城市或确认离线时不安排天气定时。只有查询时才创建临时线程，查询结束后线程退出，
不再保留天气专用的等待线程。
查询成功和失败统一按 30 分钟刷新，从上次查询开始计算。首选城市、换城市或重连不受此间隔限制。
天气页面在请求开始和完成时收到更新通知；时钟定时器只更新时间，不检查网络或查询天气。
不启用 Wi-Fi 服务的构建仍以 lwIP 是否初始化作为判断，启动、选城或手动刷新时检查。
天气详情页可手动刷新并跳过自动刷新间隔，但仍需已设置城市、网络已稳定且没有正在进行的请求；
横屏在页头城市按钮左侧显示刷新图标，竖屏显示「刷新天气」按钮。
请求进行中，横屏页头或竖屏按钮显示「刷新中…」，刷新按钮暂时不可点击。
手动点击未发起请求时，页面提示原因，例如未选城市或网络未就绪。
已有数据时保留上次成功天气；没有数据时显示「暂无天气」。

wttr.in 优先用 `format=j1` 按地区名称取得当前天气、分时和逐日预报。
完整请求失败时尝试无分时数据的 `format=j2`，当前天气仍无数据时回退到纯文本接口。
同一城市请求失败时保留上次数据；页面打开或收到天气更新时会滤掉已过去的预报日期与时段；
更换城市时清空旧数据。
wttr.in 请求未加密，但不包含账号或密钥。
城市保存在设备本地 `/data/weather_time.json`，兼容首版六城市的旧配置。
设备上原有的天气源配置和密钥文件不再读取，也不会自动删除。

## 客户接入

页面只调用 `src/weather_time_service.h` 的通用接口；`src/weather_time_service.c`
负责处理联网通知、调度查询和缓存，不处理数据源协议。
更换天气源时，实现 `src/weather_time_provider.h` 定义的
`weather_time_provider_fetch()`，替换 `src/weather_time_provider.c` 中的请求与解析即可。
接口收到地区代码和名称，返回实时天气、分时预报和最多三天的逐日预报；
三部分可以独立缺省。分时和逐日预报使用当地日期与时间。
当前实现按地区名称查询。更换来源时也要同步更新详情页的来源标签。

持久配置通过 `weather_time_get_settings()`（`include/weather_time_settings.h`）读取。
`area_code == 0` 表示未设置地区。

## 离线资源

- `res/regions.bin`：由 [`cn-division` 2026.0.1](https://www.npmjs.com/package/cn-division/v/2026.0.1)
  的 `dist/code/pca.json` 生成。覆盖大陆 31 个省级单位、333 个地级条目和
  2851 个县级条目；另有港、澳、台地区级入口，不含其下级区划，不含街镇和经纬度。
  上游许可证随 `cn-division-LICENSE.txt` 一同分发。
- `res/region_glyphs_16.bin`：地名优先用现有 HarmonyOS 16；对缺少的
  沚、埇、瀍、浉、硚、猇、鄠，用
  [Noto Sans CJK SC Regular 2.004](https://github.com/notofonts/noto-cjk/tree/Sans2.004/Sans/OTF/SimplifiedChinese)
  的 16 px 子集兜底。许可证见 `NotoSansCJK-OFL.txt`。不替换全局字库。
- 横屏详情的天气插画、定位及预报图标来自设计稿 `105-evb-ui-final.html` 内嵌的 SVG。
  晴、晴间多云、雨沿用原稿，阴、雪、雾、雷暴按同一套样式补齐。
  横屏文案复用公共 HarmonyOS 16/20，详情页温度和单位使用公共 Montserrat 字体；
  城市名继续使用原有地名补字库，首页大温度继续使用公共面板的数字字体。
  插画和图标编入主固件，天气插画只在图案变化时解码。

如果设计稿有更新，可在 Linux 上用 Cairo、librsvg 和 `lv_font_conv` 1.5.3 重新生成；
正常构建直接使用仓库里生成好的 C 文件，不需要这些工具：

```sh
python3 tools/build_detail_assets.py /path/to/105-evb-ui-final.html /path/to/NotoSansCJKsc-Regular.otf
```

更新城市表时，用 `python3 tools/build_regions.py cn-division-2026.0.1.tgz`
生成资源，并复查全表的地名字形。补字原始 OTF 的 SHA-256 为
`2c76254f6fc379fddfce0a7e84fb5385bb135d3e399294f6eeb6680d0365b74b`；
从本 App 目录执行以下命令可复现补字文件：

```sh
npx --yes lv_font_conv@1.5.3 --font NotoSansCJKsc-Regular.otf --size 16 --bpp 4 \
  --format bin --no-compress -r 0x6C9A,0x57C7,0x700D,0x6D49,0x785A,0x7307,0x9120 \
  -o res/region_glyphs_16.bin
```

G32S105 EVB 使用 `app/config/g32s10/g32s105_evb_apps_defconfig`。
首次启用天气 App 时，除了固件，也要更新含 `/fs/weather_time/` 的 `fs`；保留 `data`。
已有这些资源时，只更新天气查询调度或界面代码不需要重刷 `fs` 或 `data`。
