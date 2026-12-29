# TYcapture-AI 本机 Agent 接口（v1，0.6.0；含固定ROI与自动多目标）

接口通过 Windows 命名管道连接正在运行的 TYcapture-AI 进程，管道名称为 `\\.\pipe\TYcapture-AI-v1-<进程ID>`。例如进程 ID 为 1234 时，名称为 `\\.\pipe\TYcapture-AI-v1-1234`。仅本机、同一 Windows 用户和系统账户可访问；不开放 TCP 端口。每个程序实例一个管道，默认最多同时服务 8 个客户端连接。

每个连接独立处理一条命令，不同连接之间不会互相阻塞：某个客户端卡住不动只影响自己的连接。8 个连接全部占用时，新连接会返回 `ERROR_PIPE_BUSY`；客户端应等待后重试，并自行限制等待时间。连接读取完整响应并发送 `ACK\n` 或断开后，该连接的名额立即释放。

用户可在窗口中选择设备并启动预览，也可由 Agent 枚举设备后启动。Agent 启动时窗口中的设备选择会同步更新。

## LED 区域测量与摄像头自动调整

```text
METRICS <session>
AUTOTUNE <session>
AUTOTUNE UNDO <session>
```

三个命令均要求非零的采集会话号。单路取 `STATUS` 的 session，分屏取 `SPLIT` 的 session，使用已框选区域和该区域对应的摄像头。除撤销外，要求预览运行且 ROI 有效。读取 LF 结束的首行，再读取 `length=N` 指定的 N 字节 UTF-8 JSON 并发送 `ACK\n`。

| 命令 | 响应首行 | 行为 |
| --- | --- | --- |
| METRICS | `OK METRICS length=N` | 只读，测量最新有效 ROI 帧。调整进行中也可查询，此时读数可能反映正在尝试的设置。 |
| AUTOTUNE | `OK AUTOTUNE length=N` | 独占调整，命名管道的等待周期为 30 秒。可在属性窗口或“视图 → 取消自动调整”取消。客户端断开会取消尚在运行的请求。 |
| AUTOTUNE UNDO | `OK AUTOTUNE_UNDO length=N` | 恢复本次预览会话最近一次实际应用的调整前参数及模式，并同步保存。成功返回 `{"restored":true}`。 |

`METRICS` 的 `mode` 为 `led_screen`、`testcard` 或 `generic`。以下颜色分类规则适用于 `testcard` 与 `generic`。`classification` 按 `white/red/green/blue/black` 返回平滑后的 `mean_bgr`、稳定像素覆盖比例 `coverage` 和匹配状态 `matched`。无可用样本的类别为 JSON null。以 ROI 中心 90% 为范围，用 5×5 局部均值抑制亮点和暗缝的影响，并剔除颜色类别间的一像素边缘。黑类按亮度分布确定，白类按相对亮度和三通道均衡度确定，彩色按占优通道确定。五类稳定像素分别占至少 3% 且相对关系成立时使用测试卡模式，可使用五色条或五色色块图。

- `led_screen` 识别已校准的 5×3 LED 色块布局。`led` 返回 `white_clip_percent`（0–100）、`dot_contrast`、`green_advantage`、`white_green_chroma`（归一化色度距离）、`edge_contrast` 和 `black_p90`。调整使用固定屏内区域，每档采集 12 张稳定帧，并保留当前白平衡。
- 测试卡模式用 `bands` 返回各色读数。调整时在首帧的分类位置上测量未经平滑的 BGR 像素。
- 通用模式用 `overall` 返回整区读数。调整期间保留白平衡和自动／手动模式。
- 读数含 `mean_bgr`、`peak_bgr`（各通道 P99）、`clipped_bgr`（各通道 ≥250 的比例）、`peak`（像素最亮通道 P99）、`peak999`、`clipped`（任一通道削顶）、`clipped_white`（三通道同时削顶）、`mean_luma`、`luma01`、`luma99`、`dynamic_range`、`modulation`（`(亮度 P90+1)/(亮度 P10+1)`）、`local_contrast`（通用模式相邻像素亮度差 P95）、`bright_saturation`（通用模式最亮 20% 像素的平均饱和度）、`purity`（红绿蓝类主通道占比）及 `white_balance`（最小／最大通道 P99）。亮度单位为 8 位码值。削顶率、饱和度、颜色纯度和白平衡比在 0–1 之间。
- `AUTOTUNE` 返回 `mode`、`before_score`、`after_score`、`before`、`after`（两者结构同 METRICS）、`original`、`final`（按属性名返回 `{value,automatic}` 或 null）、`improved`、`writes`、`skipped`、`save_hresult` 和 `hints`。提示标识有 `no_ambient_reference`、`changing_content_use_static_image_or_testcard`、`green_band_blue_cast`、`clipping_at_minimum_exposure`、`original_settings_retained`、`settings_save_failed`。未找到更优设置时返回成功，`improved=false` 且保留原参数。驱动已应用而保存失败时，从 `save_hresult` 和 `hints` 获取详情。

| 错误 | 含义 |
| --- | --- |
| `0x80070057` | 命令格式错误。 |
| `0x80040209` / `0x80040227` | 未运行预览 / 预览已暂停。 |
| `0x8007051A` | 会话、来源或 ROI 几何已改变。 |
| `0x80070490` | 尚未选定区域，或当前预览没有可撤销的调整。 |
| `0x800700AA` | 正在调整或驱动属性页已打开。 |
| `0x8000000A` / `0x800700E8` | 当前帧尚未就绪或无数据。 |
| `0x800705B4` | 帧过期或调整超时。 |
| `0x800704C7` | 调整已取消，原设置已恢复。 |
| `0x8007001D` | 驱动未确认最终参数或恢复结果。 |

## 0.6.0 自动多目标扩展

在视图或画面右键菜单勾选“自动目标跟踪”，无需先框选ROI。程序持续检测多个目标并跟随；空场景、漏检、目标离开或超过300ms的来源间隙只撤销有效框并继续搜索，返回后自动重新发现。只有明确取消勾选或关闭窗口才结束模式；源、布局、镜像、缩放或会话变化会撤销旧结果并在新域重新发现。

最多同时显示8个目标，跨来源保留最多64条紧凑身份记录；满时淘汰最早不可见记录，之后返回可能分配新ID。track_id是当前自动模式内的稳定标识，类别编号按类别累计而非每帧排序，不复用已用编号；人物1/人物2、手机1/手机2是支持的编号形式，不表示这些类别在任意画面都能检出。类别尚未确认或不在检测类别中时可显示目标N。相似目标、遮挡、离场或记忆淘汰后可能产生新身份，不保证物理重识别。

每次显示同一分析原帧及其匹配框/标签。等待下一结果时，界面可短暂保留上一分析整帧，来源帧龄超过300ms时提示“上一分析帧 / 等待新结果”，最多显示到600ms；不会把旧框贴到新画面。新鲜负结果、关闭模式或来源变化立即清除历史显示。有效目标及Agent裁剪仍受300ms硬上限约束，历史显示不代表可裁剪，过期或搜索中不返回裁剪，也不退回整帧。普通FRAME、固定ROI TARGET及录像保持原语义，固定ROI可独立使用。

每条请求为ASCII单行并以LF结束；字段使用单空格，禁止额外字段：

```text
TRACKS GET
FRAME TRACK <track_id> <PNG|JPEG|BMP> <max_age_ms> <auto_session>
FRAME TRACK <track_id> <PNG|JPEG|BMP> <max_age_ms> <auto_session> NEXT <source_sequence> <timeout_ms>
```

`track_id`和`auto_session`为非零uint64（1..18446744073709551615），溢出、负数和非法字段拒绝。`max_age_ms`为0..300；`timeout_ms`为0..10000；NEXT的原始`source_sequence`可为0。`auto_session`是自动模式activation，与预览`session`不同；开启后首个结果前也可查询，关闭后列表enabled=false并保留activation值，但帧请求拒绝。UI负责开关；没有新增远程自动模式开关命令。

`TRACKS GET`首行为`OK TRACKS length=N`，后接N字节UTF-8 JSON。顶层为`enabled`、`auto_session`、`state`（off/searching/visible）和`tracks`。每项包含`track_id`、`auto_session`、`state`、`class_id`（-1未知）、`class_ordinal`、`class_name_utf8_base64`、`label_utf8_base64`、`source_id_utf8_base64`、`source_session`、`slot`、`view_revision`、`source_sequence`、`source_received_tick_ms`、`source_received_utc_filetime`、`frame_width`、`frame_height`、`position_revision`、`visibility_revision`。visible另有`roi:{x,y,width,height}`；searching只保留历史身份/时钟，不含roi，不代表当前有效像素。单路slot=-1，分屏槽位从0开始。

`FRAME TRACK`返回`OK FRAME`和length指定的PNG/JPEG/BMP。常规format/width/height/session/id_utf8_base64/length保留，其中session/id是采集管线身份；`sequence`及`received_utc_filetime`在该新命令中明确表示所选track原源。追加`track_id`、`auto_session`、`class_id`、`class_ordinal`、`label_utf8_base64`、`track_state=visible`、`visibility_revision`、`position_revision`、`view_revision`、`source_session`、`slot`、`source_id_utf8_base64`、`source_sequence`、`source_received_tick_ms`、`source_received_utc_filetime`、`composite_sequence`、`composite_received_utc_filetime`、`frame_width`、`frame_height`和`roi_x/roi_y/roi_width/roi_height`。原源时钟与合成packet时钟不可混用；tick是本机单调毫秒，FILETIME是程序收帧的UTC时间，均不是曝光时间。

NEXT仅等待该track的原source_sequence严格增加，另一槽位或合成序号增加不满足。客户端先TRACKS GET选择visible项，带其track_id/auto_session请求裁剪，再把成功响应source_sequence用于NEXT。每条请求独立连接，读完全部字节后发送ACK LF。Searching、无有效源、身份/视图/会话变化或关闭时拒绝；等待超时/过期可返回0x800705B4，无效参数0x80070057，不存在0x80070490，忙0x800700AA，具体错误由实际状态决定。编码结束和响应头首字节前再次校验原不可变lease，不在失败时改取新帧或整帧。自动crop全局最多一个租约；断连、BUSY或ACK不提前释放尚在编码的任务，最多8连接不等于8个并行自动crop。

0.6.0为有限试用版：原三张手机场景漏检仍保留，近距离裁剪图的条件阳性不能替代原场景成功；未知主体可能框住局部或一组物体。原生受控回放未达到≥15Hz及呈现/响应头p95≤100ms目标，部分4K界面p95也超过16ms。单源8个独立目标未通过。未知主体首次发现约8秒（既有LED照片回放7813ms，平移后返回4266ms）；这不是实时性能承诺，也不是物理相机验收。

旧0.5手动单目标主入口已被自动开关替换。以下TARGET协议为兼容的固定ROI/既有接口说明，不能据其历史state字段推断0.6需要手动重启自动模式。

## 0.4.0 候选与既有目标接口

Ctrl+Shift+R 在 UI 中离线分析最多三个不带类别的通用主体候选；点击、1/2/3 或 Enter 确认后才成为单个固定 ROI。候选选择期间只冻结 UI 底图，原 FRAME / FRAME NEXT 继续返回实时整帧；旧有效目标在取消时保留，几何/会话变化仍使其失效。确认后使用既有 TARGET GET、FRAME TARGET 与 FRAME TARGET NEXT，不新增候选命令或响应字段。单路CPU分析通常需数秒，分屏依次分析，Esc可取消；失败/超时/无候选可改用Ctrl+R手动框选。候选可能含背景或局部，确认后输出固定矩形裁剪；该候选步骤不执行类别检测或跨帧跟踪，不向Agent返回类别/身份标签，框线不写入图像。

## 请求和响应

客户端以 ASCII 发送一条命令和 LF（`\n`），长度不超过 1024 字节。每个连接只处理一条命令；命令及参数区分大小写，字段之间使用一个空格。

响应首行以 LF 结束，成功以 `OK` 开头，失败为 `ERR 0xXXXXXXXX`，其中值为 Windows HRESULT。帧、设备列表和格式列表响应首行带 `length`，之后紧跟该长度的图像或 UTF-8 JSON 字节。客户端读完全部响应后发送 `ACK\n` 并关闭连接；每条新命令建立新连接。空闲超过 15 秒的连接断开；单个连接的请求周期超过 30 秒也会被断开并释放名额。

管道连接的异常发生时（空闲超时、周期超时、对端中途断开、写入失败）会追加记录到 `%LOCALAPPDATA%\TYcapture-AI\agent-pipe.log`，文件超过 1 MB 后自动重新开始。该日志只记录异常，不包含客户端请求内容。

帧编码在后台线程执行，采集帧复制和会话检查仍由界面线程完成。编码结束、响应开始前会再次检查会话；此时会话已切换则返回 `0x8007051A`，预览已停止则返回 `0x80040209`。响应开始发送后会话仍可能变化，客户端应检查帧头中的会话号。客户端断连或等待超时不会中断正在执行的编码；旧任务结束前新的帧请求返回 `0x800700AA`（忙），其他命令仍可使用。关闭程序时会等待尚未结束的编码线程。

命令：

- `STATUS`：返回 `OK STATUS running=0` 或 `running=1`。分屏预览期间返回 `OK STATUS running=1 split=1 slots=<路数> session=<分屏会话号>`；单路预览时字段不变。
- `FAULT`：返回 `OK FAULT present=0`，或返回 `present=1`、故障种类 `kind`、HRESULT `hr` 和故障时是否正在录像 `recording`。种类包括 `device_lost`、`stream_ended`、`stream_error`、`monitor_error`。成功启动新的预览后清除上次故障；录像中断时文件保留，但可能不完整。
- `DEVICES`：返回 `OK DEVICES count=... length=...`，后接 UTF-8 JSON 数组。每项包含 `id_utf8_base64` 和 `name_utf8_base64`；分别 Base64 解码后按 UTF-8 读取设备标识和显示名称。
- `START <id_utf8_base64>`：使用 `DEVICES` 返回的标识启动预览，成功返回 `OK DEVICE session=... id_utf8_base64=...`。已有预览运行时须先停止，设备不在当前枚举列表时返回错误。
- `STOP <session>`：停止指定会话的预览，成功返回 `OK STATUS running=0`；会话过期或正在录像时返回错误，录像不会被远程停止命令中断。
- `DEVICE`：返回当前预览的 `session` 和 `id_utf8_base64`；未启动预览时返回错误。标识为 DirectShow 设备 moniker 的 UTF-8 字节再经 Base64 编码，不是设备显示名称。
- `FORMATS CAPTURE` 或 `FORMATS PREVIEW`：返回该引脚公开的格式列表，首行包含会话、设备标识、`count` 和 JSON 字节数 `length`。JSON 数组项包含 `index`、媒体子类型 GUID `subtype`、`width`、`height` 和以 100 纳秒为单位的 `frame_interval_100ns`。索引仅对当前设备和会话有效；设备可能不提供某一引脚的格式枚举接口。
- `FORMAT CURRENT CAPTURE` 或 `FORMAT CURRENT PREVIEW`：返回设备当前格式及会话号。
- `FORMAT SET CAPTURE <session> <index>`：使用对应会话的列表索引切换格式；也支持 `PREVIEW`，但取决于驱动接口。返回实际读回格式和新会话号，过期会话返回 `0x8007051A`。录像中禁止切换。切换失败时尝试恢复原格式和预览；若设备或重建失败，客户端应重新查询状态和当前格式。
- `CONTROL GET brightness`：返回 `OK CONTROL value=... min=... max=... step=... default=... capabilities=... flags=...`。
- `CONTROL SET brightness 128 manual`：设置值和模式，并返回驱动重新读取的实际值。模式为 `manual` 或 `auto`；设备不支持、超出范围或步长不匹配时返回错误。
- `CONTROL GET <session> brightness`、`CONTROL SET <session> brightness 128 manual`：按会话读取或设置，成功响应额外包含 `session` 和 `id_utf8_base64`；会话过期返回 `0x8007051A`。建议 Agent 使用带会话号形式，避免对已切换的设备执行旧命令。无会话号的旧形式仍可用，但不提供此保护。
- `CONTROL LIST <session>`：依次查询 17 项图像和摄像机属性，返回 `OK CONTROLS session=... id_utf8_base64=... count=17 length=...`，后接 UTF-8 JSON 数组。每项包含 `name`、`kind`（`video` 或 `camera`）和十六进制 HRESULT 字符串 `hr`；查询成功时另含 `value`、`min`、`max`、`step`、`default`、`capabilities`、`flags`，失败时不包含这些值。命令检查会话，过期返回 `0x8007051A`。列表逐项向驱动读取，不是原子快照，也不代表某一视频帧的精确参数；驱动响应慢时该命令可能阻塞界面线程。
- `FRAME PNG 2000`：返回 PNG 图像；也支持 `JPEG` 和 `BMP`。最后一个参数是允许的最大帧龄，单位毫秒，范围 0 至 60000。超时或没有帧时返回错误。
- `FRAME PNG 2000 <session>`：仅从指定会话取帧；会话过期返回 `0x8007051A`。
- `FRAME NEXT PNG 2000 <session> <after_sequence> <wait_ms>`：等待同一会话内序号严格大于 `after_sequence` 的帧；支持 `PNG`、`JPEG`、`BMP`。`wait_ms` 为 0 至 10000 毫秒，0 表示只检查当前帧；等待超时返回 `0x800705B4`。`2000` 仍表示复制帧时允许的最大帧龄，编码和传输所需时间不计入该帧龄。响应格式与 `FRAME` 相同。
- `SPLIT`：分屏预览期间返回 `OK SPLIT session=... slots=... length=...`，后接 UTF-8 JSON 数组，每项包含 `slot`、`id_utf8_base64`、`name_utf8_base64`、`zoom_percent`（该路软件缩放百分比）、`mirror`（该路软件水平镜像开关）、`driver_zoom`（该路是否可用驱动缩放）和 `driver_zoom_value`（驱动当前值）。非分屏状态返回 `0x80040227`。该命令只读，不修改设备参数。

可用参数名：图像参数 `brightness`、`contrast`、`hue`、`saturation`、`sharpness`、`gamma`、`color_enable`、`white_balance`、`backlight`、`gain`；摄像机参数 `pan`、`tilt`、`roll`、`zoom`、`exposure`、`iris`、`focus`。摄像机参数由 DirectShow `IAMCameraControl` 提供，取值单位及支持情况由设备驱动决定；例如曝光值并非统一的毫秒数。查询和设置失败返回驱动错误，不能据此假设全部设备均支持。

帧响应包含格式、尺寸、`sequence`、`received_utc_filetime`、`session`、`id_utf8_base64` 和图像字节数 `length`。`sequence` 在当前预览会话内递增；每次成功启动预览或关闭格式属性页并恢复预览后 `session` 递增，进程重启后重新计数，应结合进程 ID 使用。时间是程序收到帧时的 Windows UTC FILETIME，不是曝光时间。图像来自与预览相同的采集流；驱动参数设置后的实际生效帧尚无法精确判定。

用户尝试切换设备水平或垂直翻转时，只要已向驱动发出设置调用，就会清除缓存帧并更新会话号，即使驱动返回错误；设备是否将翻转应用于 Agent 帧、录像或其他引脚由驱动决定。在途旧帧可能随后到达，不能保证新会话首帧已经翻转。

用户暂停预览时，界面显示冻结帧，采集与 Agent 取帧继续运行，返回的 Agent 帧可能不同于当前冻结画面。

单路预览启用软件缩放或“软件水平镜像”时，`FRAME` 和 `FRAME NEXT` 对复制的 RGB 帧应用相应处理，再进行 PNG、JPEG 或 BMP 编码；输出尺寸保持采集帧尺寸。软件缩放的预览由渲染器裁剪显示，Agent 帧采用软件采样，因此边缘与插值结果不保证逐像素一致。H.265 录像在独立采集分支应用相同的缩放比例和软件镜像，AVI/WMV 不应用这两项软件处理；摄像头驱动缩放的生效范围由设备决定。单路和分屏滚轮均为以鼠标位置为焦点的软件裁剪缩放（分屏每路独立焦点，放大后按住左键拖动可平移，松开即停止，仅移动鼠标不改变焦点，最小模式拖动仍移动窗口），预览、Agent、截图和 H.265 录像读取同一帧缓存并应用相同焦点与比例；驱动 CameraControl_Zoom 不参与滚轮路径，仍可由本接口的 CONTROL SET/GET 显式调用。分屏预览期间界面“截图”按钮、剪贴板复制和定时截图保存的是合成画面；单路预览时保存该路原始采集画面。分屏可通过“视图 > 设备方向”逐路设置软件水平镜像，合成前对对应画面处理；停止分屏后镜像设置重置。

原整帧命令中，软件缩放或软件镜像的改变不会递增 `session` 或 `sequence`，整帧响应也不包含处理参数或版本。`sequence` 表示采集回调的帧序号：同一原始帧在调整前后可能返回相同序号但不同图像；已经复制到后台编码线程的请求可能在设置变更后仍返回旧效果。需要确保新效果时，客户端应在用户完成设置后发起新的请求；需要新采集帧时再用 `FRAME NEXT` 等待更大序号。该方法不保证驱动控制已生效。

如果用户开启了 `Remember camera controls`，`START` 会在同一设备启动时尝试恢复保存的控制值；恢复失败不会使 `START` 失败，客户端应使用 `CONTROL GET` 或 `CONTROL LIST` 读取实际值。隔离配置下，真实 USB 摄像头跨进程 Agent 将亮度从 128 保存为 160 并恢复；基准和恢复后的 PNG 均可解码，100 点平均亮度分别为 127.25 和 149.48。测试后原值及模式已恢复。这是单次设备和场景证据，不能据此确定其他设备的生效延迟或图像效果。

VMR9 十字线作为预览渲染叠加，帧接口使用渲染器之前的采样数据。真实摄像头、隐藏窗口诊断副本的 H.265 录像期间，开启十字线后跨进程读取亮度和 PNG 成功，PNG 中心行列未出现贯穿画面的白色线条；这是单次场景检查，不证明所有设备、场景或录像帧均不受叠加影响。

View 菜单中的 Image controls 使用同一设备控制路径；隔离桌面内置摄像头实测面板提高亮度后，Agent 读取到新值，调整前后 PNG 的 100 点抽样平均亮度为 130.0 和 154.7，原值及模式已恢复。驱动何时将调整应用到画面仍取决于设备；该结果仅代表本次设备和场景。

需要获取参数调整后的后续画面时，可先设置参数，再读取一帧取得基准序号，随后使用 `FRAME NEXT` 获取更大序号。序号递增只证明采集回调收到后续帧，不能证明驱动已将参数变化应用到该帧；必要时需结合设备延迟和画面内容判断。等待期间占用当前连接的名额，可由客户端断开；其他客户端使用各自的连接，不会被阻塞。

## 0.2.0 固定区域目标（2026-11-11）

本扩展读取用户明确选定的固定区域或显式启动的跟踪区域，不提供远程框选或语义/身份识别。原 `FRAME` / `FRAME NEXT` 的语法和整帧响应保持兼容；目标不可用时，新命令不会回退成整帧。单路和分屏各自的会话号可能相同，客户端还须核对 `mode` 和目标版本。

```text
TARGET GET <session>
FRAME TARGET <PNG|JPEG|BMP> <max_age_ms> <session> <target_revision>
FRAME TARGET NEXT <PNG|JPEG|BMP> <max_age_ms> <session> <target_revision> <after_sequence> <wait_ms>
```

`session` 和 `target_revision` 必须为非零整数；`max_age_ms` 范围为 0–60000，`wait_ms` 为 0–10000。每次命令仍单独连接、读取完整数据并发送 `ACK\n`。客户端先取得当前会话号，查询目标，再使用响应中的目标版本请求裁剪帧。

### TARGET GET 响应

首行为 `OK TARGET session=... length=...`，随后为 `length` 字节 UTF-8 JSON。始终包含：

| 字段 | 含义 |
| --- | --- |
| `active` | JSON 布尔值，是否存在活动区域 |
| `state` | `fixed_roi`、`initializing`、`tracking`、`suspect`、`lost`、`none` 或 `invalidated` |
| `reason` | 空字符串表示活动目标或尚未选择；`cleared` 表示已清除；其他值说明失效原因，客户端不应假定枚举永不扩展 |
| `mode` | 当前预览为 `single` 或 `split` |
| `target_revision` | 创建、启动、停止、替换、清除、丢失或失效时递增的目标版本；单纯移动不递增；初始值可能为 0，0 不可用于取裁剪帧 |
| `view_revision` | 目标绑定的几何处理版本；非活动状态下不是当前画面的实时几何快照 |

活动时另包含 `selection_sequence`、`selection_received_utc_filetime`（选择底图的序号与接收时间）、`frame_width`、`frame_height`、`x`、`y`、`width`、`height`、`slot`、`source_id_utf8_base64`、`zoom_percent`、`mirror`（JSON 布尔值）、`focus_x`、`focus_y`。设备标识为对应源 moniker 的 UTF-8 Base64；单路 `slot=-1`，分屏为从 0 开始的槽位编号。缩放、镜像与焦点为选择时的状态。

坐标原点是有效帧左上角，区域为整数像素半开区间 `[x,x+width) × [y,y+height)`，最小 2×2。有效帧已应用当前软件焦点缩放及软件镜像；分屏坐标位于整张合成帧中，区域仅覆盖一个非空槽位的真实图像。窗口留边、槽位留边和跨槽区域不能作为目标。

### 裁剪帧响应

首行为 `OK FRAME`，保留原有 `format`、`width`、`height`、`sequence`、`received_utc_filetime`、`session`、`id_utf8_base64`、`length`，追加：

```text
target_revision=... view_revision=... frame_width=... frame_height=...
roi_x=... roi_y=... roi_width=... roi_height=... slot=... source_id_utf8_base64=...
position_revision=... tracking_sequence=... source_sequence=...
source_received_utc_filetime=... tracking_score=... tracking_state=...
```

实际响应为一行，上述换行仅用于排版。`width/height` 是裁剪输出尺寸；`frame_width/height` 是裁剪前有效帧尺寸。整帧 `id_utf8_base64` 保持原含义（分屏为 `TYcapture-AI:split`），`source_id_utf8_base64` 指向所选槽位设备。ROI 框是界面辅助线，不写入返回图像、截图或录像。

裁剪帧的 `sequence` 对应实际本次取帧，可能晚于 `selection_sequence`。连续读取时以本次响应序号作为下次 `after_sequence`，循环 `FRAME TARGET NEXT`。本版没有持久视频推流或独立 ROI 录像编码器。分屏序号是合成帧序号；接收时间继承参与合成的最旧源帧，不是合成时间、同步曝光时间或每路独立序号。

### 生命周期和错误

选择时只冻结界面底图，采集、录像及 Agent 继续；确认后恢复实时画面。仅移动鼠标不影响目标。滚轮缩放、拖动平移、镜像、设备/格式/分屏布局和几何控制变化使目标失效，需要重新框选；打开驱动设备或格式属性页也会保守使目标失效，需要重新框选；单纯亮度/对比度变化保留区域。窗口移动、改尺寸及显示比例只改变显示映射，不改变有效帧 ROI。外部硬件引起的几何变化不保证可检测，客户端应结合画面判断。

| 情况 | HRESULT |
| --- | --- |
| 无活动目标 | `0x80070490`（ERROR_NOT_FOUND） |
| 会话、目标版本、模式或几何版本不匹配 | `0x8007051A`（ERROR_REVISION_MISMATCH） |
| 非法命令、格式或参数 | `0x80070057`（E_INVALIDARG） |
| 超出允许帧龄或等待超时 | `0x800705B4`（ERROR_TIMEOUT） |
| 预览未连接 | `0x80040209`（VFW_E_NOT_CONNECTED） |

失效或清除也推进版本；持旧版本取帧可能先返回版本不匹配，重新查询才能确定当前状态。请求进入和后台编码完成、开始发送前均校验绑定状态；已开始传输后目标仍可能变化，客户端须核对响应版本。目标不跨进程保存，程序不会因框选自动把图像保存到磁盘。

## 验证状态

0.2.0 审查补充：驱动设备属性页开启前保守失效、TARGET GET 读取前同步几何版本两项修正已核验。旧实现红色回归 37 项中 1 项失败；修正后 37 项全通过、退出码 0，真实设备属性页打开期间 TARGET GET 返回 active=false。此为同源诊断回归，Word 中 35 项记录保留此前独立轮次，不改写为最终 EXE 证据。


0.2.0 扩展验证：第三轮同版源码诊断入口 `SUMMARY checks=35 failures=0`，`STAGE EXIT code=0`；增加慢编码注入期间替换目标后拒绝旧裁剪、`FRAME TARGET NEXT` 有界超时、固定目标仍可最小模式拖动窗口。慢编码是注入场景，不是实际编码器卡死证明。手册采用本轮冻结的 single/selecting/split 三张实际界面截图。最终发布 EXE 单独验证，不以诊断入口结果替代。


2026-11-11 0.2.0 固定 ROI：隔离桌面同版源码诊断入口使用两个不同真实摄像头，`SUMMARY checks=30 failures=0`，最终 `STAGE product_entry_returned`。验证旧整帧 PNG、空目标拒绝整帧回退、反向框选、单路 PNG 761×551 与目标尺寸一致、NEXT JPEG 序号从 45 增至 59、缩放/镜像后 BMP 761×495 可解码，以及双路合成帧 1280×720 中 slot 0 的 PNG 裁剪 602×320 和来源设备元数据。最小模式框选不移窗、Esc 优先取消、焦点保持、清除恢复渲染器及缩放/分屏镜像失效也通过。诊断入口仅增加进程本地独立注册表根与隔离桌面控制，使用产品窗口与消息循环；不是最终发布 EXE 的复测。首轮分屏未就绪且关闭未结束，原日志保留；第二轮成功不构成首轮失败根因已确认。四台独立设备、长时 ROI 负载、多 DPI、物理人手操作和录像全量仍未验。

2026-11-10 多连接并发改造与 v18 验证：管道服务端由单实例改为默认 8 个并发连接，每个连接独立状态机与独立后台编码线程，空闲 15 秒、请求周期 30 秒双重超时，异常事件记录到 `%LOCALAPPDATA%\TYcapture-AI\agent-pipe.log`。单元测试覆盖单连接回归、两客户端并发、卡死客户端不阻塞其他连接、空闲超时释放名额，运行通过。隔离桌面两台摄像头加一个音频输入、分屏 2 路 + H.265 录像的 30 分钟长稳中，305 次 STATUS、305 次 FRAME、305 次 FRAME NEXT 全部成功，51/51 次客户端中途断开后服务端全部存活，408 次并发取帧全部成功，录像由 1,609,322 字节增长至 1,841,728,799 字节无增长停顿，FFmpeg 以 `-xerror` 完整解码通过。原 10 分钟运行中管道停摆的触发路径仍未复现，本次改造消除的是单实例连接饥饿类风险，不等于已确认原始根因。

2026-11-10 分屏与单路混合状态验证：隔离桌面两台摄像头中，分屏期间 `STATUS` 返回 `OK STATUS running=1 split=1 slots=2 session=1`，`SPLIT` 返回两个槽位的设备与缩放/镜像状态；开启第 1 路镜像后重查确认 `mirror` 由 0 变 1；非分屏状态下 `SPLIT` 返回 `ERR 0x80040227`，单路 `STATUS` 仍为 `OK STATUS running=0`。分屏截图为 1280×720 PNG，与 Agent 合成帧左半平均绝对差 3.945、右半 1.150；单路截图为 1920×1080，与合成帧左半差 81.240、右半 98.427。两帧取自不同时刻，仅证明分屏截图为合成画面，不构成逐像素一致性证明。

2026-11-06 本机内置摄像头验证：跨进程枚举、启动、查询、PNG 帧传输和停止，窗口设备选择同步；重复启动、未知设备和过期会话停止被拒绝，录像期间的停止保护在采集层验证。设备标识、采集格式列表和预览重启会话号也已检查；该设备的预览引脚格式查询返回 `E_NOINTERFACE`。跨进程将采集格式从 1920×1080 切换到 1280×720，取得 1280×720 帧并恢复到原格式；MJPEG AVI 输出和结束录像后的格式保持均为 1280×720。亮度从 128 临时设置为 160 后，画面抽样亮度由 111.93 增至 177.35，随后设置并回读恢复至 128、手动模式。这是单次设备和场景证据，不代表其他设备或所有图像控制都已验证。其他设备与格式、断连恢复及并发客户端尚未完成端到端验证。该接口仍处于第一阶段开发中。

图事件处理使用真实 DirectShow 事件队列测试，并在诊断副本中注入采集错误验证预览停止、录像中断及文件保留；这不是物理拔插或真实磁盘耗尽测试。正常内置摄像头预览和短时录像中未观察到误报。

2026-11-07 录像收尾错误：隔离桌面诊断副本在手动停止 H.265 录像的收尾阶段注入 `0x8007007A`；Agent `FAULT` 返回 `present=1 kind=stream_error`、原始错误码及 `recording=1`，重新启动预览后清除。真实摄像头正常录像停止、预览恢复和视频解码测试未发现故障误报；注入不代表真实编码器或磁盘故障。

2026-11-06 摄像机参数：内置摄像头通过命名管道读取曝光范围 -14 至 -5、步长 1、当前自动模式；将当前值及自动模式写回后，读取仍为 -14、自动模式。`focus`、`pan`、`tilt`、`roll`、`zoom`、`iris` 返回 `0x80070490`。未改变曝光模式或验证曝光变化对画面的影响，也未验证其他设备。

2026-11-06 会话保护：隔离桌面内置摄像头停止并重启后，会话从 1 变为 2；旧会话的控制读取、控制写入及取帧均返回 `0x8007051A`，亮度读回保持不变。新会话的亮度当前值及模式写回、PNG 帧和设备标识通过；旧格式控制读取仍可使用。该测试未覆盖其他设备及并发重入。

2026-11-07 外接 USB 摄像头：`Web Camera` 的亮度范围读取为 0–255、当前值 128；跨进程测试中，新会话可读取亮度并获取 PNG，旧会话的控制读取、控制写入和帧请求均返回 `0x8007051A`。另一次隔离桌面诊断中，通过界面提高亮度后，Agent 读回新值，PNG 的 100 点抽样平均亮度从 107.3 增至 133.3，原亮度及手动模式已恢复并读回。隔离桌面诊断副本还验证 H.265 录像期间按当前会话读取亮度和 PNG，录像文件可解码；未验证并发客户端、HDMI 采集卡或长时间录像。

2026-11-07 帧后台编码：工作线程测试验证实际 PNG 编码；慢编码注入配合内置摄像头和命名管道验证轮询不等待编码、会话切换拒绝旧帧、客户端断连后状态命令可用、工作线程忙时拒绝新帧以及任务结束后恢复取帧。内置摄像头测试验证 PNG、JPEG、BMP 管道响应的完整长度及文件签名；正式程序隐藏窗口跨进程验证启动、PNG 解码和停止。慢编码为注入测试，尚未验证高分辨率长期负载、真实编码器卡死及多客户端并发。

2026-11-07 等待新帧：真实内置摄像头及命名管道测试验证序号递增、等待超时、会话切换拒绝和客户端断连恢复；正式程序隐藏窗口跨进程验证返回可解码 PNG 且序号递增。尚未验证低帧率设备、拔插和长时间并发使用，也未将后续序号作为设备参数生效的证明。

2026-11-07 控制列表：正式程序跨进程用内置摄像头验证 17 项 JSON 名称及状态、亮度范围与单项查询一致、未启动及过期会话拒绝；未改变设备参数。其他驱动、缓慢驱动和查询期间设备拔插尚未验证。

2026-11-07 连接争用：管道服务测试中，第一个客户端读取状态响应后保持连接，第二个客户端连接返回 `ERROR_PIPE_BUSY`；第一个客户端发送 ACK 并关闭后，第二个客户端成功连接并读取状态。该测试在同一测试进程内运行，未覆盖多进程高并发或长时间运行。

2026-11-08 多进程争用：隔离配置的程序副本使用真实摄像头预览，在连接占用期间启动 4 个独立客户端；各客户端遇到忙状态并限时重试，随后各完整读取 3 帧 PNG 并检查签名。未对这些图像解码，也未覆盖更大并发、长时间运行和传输中断。

2026-11-08 分屏取帧：View 菜单启动分屏后，`FRAME PNG`、`FRAME JPEG` 和 `FRAME BMP` 均返回合成画面，响应的 `id_utf8_base64` 为 `TYcapture-AI:split`，session 为分屏会话号；客户端 ACK 并重新连接后发送 `FRAME NEXT`，2 路真实摄像头验证第二次 PNG 序号严格递增。分屏期间控制类命令不适用并返回错误；尚未验证并发及录像中的分屏帧。

2026-11-07 帧响应争用：隔离桌面运行的产品源码诊断副本使用真实 USB 摄像头，另一进程的第一个连接完整读取 PNG 响应并检查 PNG 签名后暂不发送 ACK；第二个连接返回 `ERROR_PIPE_BUSY`。第一个连接确认并关闭后，第二个连接成功读取 `running=1`。两个客户端连接位于同一诊断进程；未验证多客户端进程同时争用、图像解码或长期运行。

2026-11-09 分屏录像中取帧：隔离桌面正式构建使用两台摄像头及一个音频输入录制 H.265；录像状态下跨进程读取 PNG 和 `FRAME NEXT`，确认分屏设备标识、会话一致、序号递增及 PNG 签名，随后正常停止录像并完整解码音视频。该次检查未对 PNG 完整解码或逐像素比较，也未测试多个并发客户端、长期运行或物理声画同步。

2026-11-09 录像中分屏 PNG 补测：同样的两摄像头及单音频 H.265 录像场景中，录像期间取得的 PNG 和 `FRAME NEXT` PNG 均以 Pillow 完整解码为 1280×720 RGB；会话一致且序号递增，录像音视频完整解码，诊断帧和录像已删除。未逐像素比较录像与 Agent 画面，也未验证多客户端或物理声画同步。

分屏三路输出说明：源码中合成帧发布到同一缓存，预览、H.265 录像和 Agent 分别从该缓存读取；读取发生在不同时间，不能保证三个输出对应同一帧序号。H.265 有损编码、Agent 图片格式及预览缩放也可能产生像素差异。

2026-11-09 分屏滚轮缩放：隔离桌面两路摄像头测试，第 1 路驱动不支持 Zoom，滚轮后状态栏显示软件 125%；另一次第 2 路驱动值由 100 调至 110，状态栏显示约 1.10 倍，测试后恢复 100、手动模式并读回。两次各自完成录像期间 Agent PNG、`FRAME NEXT` 和音视频解码。合成输入测试验证只缩放目标槽位；真实录像与 Agent 帧未逐像素比较，未验证物理声画同步或四台独立设备。

2026-11-09 分屏逐路镜像：合成输入测试覆盖单路镜像、与软件缩放组合以及另一槽位像素不变；两摄像头隔离桌面检查菜单启用和勾选，开启第 1 路镜像后录像期间 Agent PNG / FRAME NEXT 及音视频可解码，并在录像期间关闭镜像。未逐像素比较真实录像和 Agent 图像，未验证四台独立设备或声画同步。

2026-11-10 分屏长稳、并发客户端与传输中断：隔离桌面两台摄像头（Web Camera、Integrated Camera）和一个音频输入，分屏 2 路预览 + H.265 录像，并行运行 8 个并发客户端取帧、客户端连接中途断开以及周期性 `STATUS`/`FRAME`/`FRAME NEXT` 检查。5 分钟复测：40 次 `STATUS`、40 次 `FRAME`、40 次 `FRAME NEXT` 全部成功，7 次中途断开均存活，7 轮并发共 56 次取帧全部成功；12 分钟长稳：94 次三类命令全部成功，16 次断开均存活，16 轮并发共 128 次取帧全部成功，程序正常退出，录像文件完整解码。`STATUS` 响应延迟平均 75 ms、最大 109 ms；`FRAME` 响应延迟平均 689 ms、最大 719 ms。一次 10 分钟运行中后段约 3.5 分钟 `STATUS` 不再响应、`FRAME` 超时增至 18 次，客户端断开后存活 5/8；该现象在随后 5 分钟和 12 分钟两次运行中未复现，记为未复现的异常。本次仅覆盖两台摄像头、2 路分屏和一个音频输入，未验证四台独立设备、更长时长、声画事件同步或磁盘故障。

2026-11-10 滚轮改为鼠标焦点软件裁剪：单路和分屏滚轮不再调用驱动 Zoom，统一在软件侧按鼠标归一化焦点裁剪（100%–400%，每格 25%），当时鼠标移动实时更新焦点（当前交互见上文）；驱动 CameraControl_Zoom 仍可通过本文件的 CONTROL GET/SET 显式使用。FRAME/FRAME NEXT、截图与 H.265 录像应用相同焦点与比例，输出尺寸不变。隔离桌面单路实机以 BMP 取帧验证焦点切换与回归（帧平均绝对差 61.08 / 1.35，同焦点自然漂移 1.14，状态栏正确显示 200% 与重置后的 100%）；分屏路径经合成输入单元测试，未做两台实机验证。
