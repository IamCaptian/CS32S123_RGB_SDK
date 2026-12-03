# CS32S123 / watch320 BLE 接口与 GATT 服务梳理

> 来源：对 SDK 源码的静态分析（`platform/libs/api_ble.h`、`platform/bsp/bsp_ble/`、`platform/bsp/bsp_app/`）。
> 工程：`projects/watch320`；整理时间：2026-11-17。
> 说明：部分服务/特征值由宏开关控制，文中已标注“当前工程是否启用”。

---

## 一、代码分层

| 层次 | 主要文件 | 作用 |
|---|---|---|
| 协议栈 API | `platform/libs/api_ble.h` | 广播、连接、notify、GATT Server 构建、ANCS/AMS、adv0 |
| BSP 封装 | `platform/bsp/bsp_ble/ble.c`、`ble.h`、`bsp_ble.h` | GATT 初始化、事件分发、本地地址、一键双连 |
| 应用通道 | `platform/bsp/bsp_ble/app_ab_link.c/.h`、`app_blue_fit.c/.h`、`app.c/.h` | 自定义 GATT 服务注册、数据收发队列 |
| HID | `platform/bsp/bsp_ble/hid/ble_hid_service.c/.h` | HID over GATT（HOGP） |
| OTA | `platform/bsp/bsp_ble/bt_fota.c/.h` | BLE FOTA 服务 |
| 业务协议 | `platform/bsp/bsp_app/ab_command/app_ab.c/.h`、`platform/libs/api_app.h` | AB 协议命令处理 |
| iOS 通知/音乐 | `platform/bsp/bsp_ble/bsp_ancs.*`、`bsp_ams.*`、`platform/bsp/bsp_app/app_ancs.*` | ANCS / AMS 客户端 |

---

## 二、当前工程的 BLE 配置（`projects/watch320/config.h`）

| 宏 | 当前值 | 说明 |
|---|---|---|
| `LE_EN` | 1 | BLE 总开关 |
| `LE_PAIR_EN` | 1 | 使能加密配对 |
| `LE_SM_SC_EN` | 1 | 使能 LE Secure Connections，一键双连需要 |
| `LE_ADV_POWERON_EN` | 1 | 上电默认广播 |
| `LE_ATT_NUM` | 45 | 最大 GATT 属性条数，handle 范围 1~45 |
| `USE_APP_TYPE` | `APP_BLUE_FIT` | 选择 `app_blue_fit.c` 的服务表 |
| `LE_ANCS_CLIENT_EN` | 1 | ANCS 客户端 |
| `LE_ANCS_MANUAL_EN` | 1 | 需手动调用 ANCS 连接接口 |
| `LE_AMS_CLIENT_EN` | 1 | AMS 客户端 |
| `LE_ADV0_EN` | 0 | 无连接广播（adv0）未启用 |
| `LE_WIN10_POPUP` | 0 | Win10 Swift Pair 未启用 |
| `LE_AB_FOT_EN` | 0 | BLE FOTA 服务未启用 |
| `LE_HID_EN` | 0 | BLE HID 服务未启用（子项 Consumer/Digitizer/Mouse 为 1，Keyboard 为 0） |
| `LE_SERVICE_CHANGED` | 0 | GATT Service Changed 未启用 |
| `SECURITY_PAY_EN` | 未定义（按 0 处理） | 支付宝 BLE 服务未启用 |

GAP 设备名：`ble_set_gap_name(xcfg_cb.le_name, ...)`，默认 `XCFG_LE_NAME = "BT-CS32S123"`（`projects/watch320/xcfg.h:63`）。

---

## 三、广播与扫描响应

### 3.1 广播 API（`api_ble.h`）

| 接口 | 说明 |
|---|---|
| `ble_set_adv(chanel, type)` | 设置广播通道/类型 |
| `ble_set_adv_interval(u16)` / `ble_get_adv_interval()` | 广播间隔，单位 625us |
| `ble_set_adv_data(buf, size)` | 设置广播数据（≤31B） |
| `ble_set_scan_rsp_data(buf, size)` | 设置扫描响应数据（≤31B） |
| `ble_adv_en()` / `ble_adv_dis()` | 宏，内部 `bt_ctrl_msg(BT_CTL_BLE_ADV_ENABLE/DISABLE)` |
| `ble_set_gap_name(name, len)` | 设置 GAP 设备名 |
| `ble_adv0_set_intv/set_ctrl/get_adv_en/update_adv/idx_update` | 无连接广播 adv0（与连接广播独立） |

上电默认广播间隔：`ble_get_adv_pwron_interval()` 返回 `0x60`（60ms）。

### 3.2 `APP_BLUE_FIT` 模式的广播包

`app_blue_fit.c:64-80`：

```
广播数据（共 17 字节）：
10 FF A7 06 02 02 00 00 00 00 00 00 00 00 00 00 00
^^ ^^ ^^^^^ ^^ ^^
|  |  |     |  PID = 0x0002（偏移 5~6）
|  |  |     VID = 0x02（CS_MATE_VID，偏移 4，广播协议版本）
|  |  CID = 0x06A7（偏移 2~3，Manufacturer ID）
|  AD Type = 0xFF（Manufacturer Specific Data）
AD Length = 0x10

Flags 段（前 3 字节）：
02 01 06     // LE General Discoverable + BR/EDR Not Supported

扫描响应：
0E 09 'C''S''3''2''S''1''2''3''-''B''L''E'   // Complete Local Name: CS32S123-BLE
09 16 02 38 00 00 00 00 00 00                 // Service Data, UUID 0x3802 + 6 字节本机 BLE 地址
```

- 扫描响应里的名称会被 `xcfg_cb.le_name` 覆盖（`ble_get_scan_data()`）。
- MAC 写入偏移：`ADV_MAC_POS = 10`；`CS_MATE_VID > 1` 时地址先做 `^0xAD` 混淆。
- BID 写入偏移 `ADV_BID_POS = 17`，已超出该数组的 17 字节长度，是否随包发出需实测确认。
- 相关宏：`CS_MATE_VID=2`、`CS_MATE_BID=0x000000`、`ADV_VID_POS/ADV_MAC_POS/ADV_FMASK_POS/ADV_BID_POS`。

### 3.3 `APP_AB_LINK` 模式的广播包

`app_ab_link.c:31-43`：

```
广播数据：
02 01 02                                      // Flags: LE General Discoverable + BR/EDR Not Supported
03 FF A7 06                                   // Manufacturer Specific Data, CID 0x06A7
09 FF 'C''h''i''p''s''e''a''.'                // 本机名（注意 type 写的是 0xFF）

扫描响应：
08 09 'B''L''E''-''B''O''X'                  // Complete Local Name: BLE-BOX
```

### 3.4 adv0（无连接广播，当前关闭）

`adv0.c`：`cfg_ble_adv0_en = LE_ADV0_EN * BLE_ADV0_EN_BIT`；启用 `LE_WIN10_POPUP` 时广播 Microsoft Beacon（CID 0x0006，含 BR/EDR 地址与设备名）。

---

## 四、GATT 服务与特征值

> 说明：`handle` 由 `ble_gatts_service_add/ble_gatts_characteristic_add` 在运行时顺序分配，代码中不写死；下列为 UUID、属性与用途。
> GAP/GATT 的基础属性由协议栈（`libbtstack.a`）负责，应用层只注册下列业务服务。

### 4.1 当前工程（`APP_BLUE_FIT`）实际注册的服务

#### (1) UART / NUS 风格透传服务 —— 主数据通道

`app_blue_fit.c:82-129`，注册于 `app_blue_fit.c:497-512`。

| 项目 | UUID | 属性 | 说明 |
|---|---|---|---|
| Service | `6E400001-B5A3-F393-E0A9-E50E24DCCA9E` | Primary | 主服务 |
| TX（下行） | `6E400003-B5A3-F393-E0A9-E50E24DCCA9E` | `NOTIFY` | 设备→手机；`client_config` 初值为 NOTIFY(1) |
| RX（上行） | `6E400002-B5A3-F393-E0A9-E50E24DCCA9E` | `WRITE_WITHOUT_RESPONSE` | 手机→设备 |

数据流：

- 手机写 RX → `gatt_callback_app()` 入队 → `ble_app_watch_process()` 判断 `handle == gatts_rx_base.handle` → `ble_uart_service_write()`（见 `platform/libs/api_app.h`）。
- 设备发 TX → `app_protocol_tx()` → `ble_tx_notify(gatts_tx_base.handle, buf, len)`；首字节为 4bit 序号（`0x0~0xF` 循环），相机传输时例外。
- Notify 缓冲池：默认 4 个 × 69B；`SECURITY_PAY_EN` 时为 4 × 110B；`LE_AB_FOT_EN` 时 `att_get_max_mtu()` 返回 512。

#### (2) 支付宝 BLE 服务（未启用）

`app_blue_fit.c:131-164`，受 `SECURITY_PAY_EN` 控制（当前未定义 → 不注册）。

| 项目 | UUID | 属性 |
|---|---|---|
| Service | `00003802-0000-1000-8000-00805F9B34FB` | Primary |
| 特征值 | `00004A02-0000-1000-8000-00805F9B34FB` | `READ \| WRITE \| NOTIFY` |

#### (3) GATT Service Changed（当前关闭）

`app_blue_fit.c:204-225`，受 `LE_SERVICE_CHANGED` 控制。

| 项目 | UUID | 属性 | 说明 |
|---|---|---|---|
| Service | `00001801-0000-1000-8000-00805F9B34FB` | Primary | GATT 服务 |
| 特征值 | `00002A05-0000-1000-8000-00805F9B34FB` | `INDICATE` | 读取/指示 handle 范围 `0x0001~0xFFFF` |

#### (4) BLE HID 服务（当前关闭，`LE_HID_EN=0`）

`ble_hid_service.c:186-429`。启用后会额外注册 Device Information 与 HID 两个 Primary Service。

**Device Information Service（DIS）**

| 项目 | UUID | 属性 | 值 |
|---|---|---|---|
| Service | `0000180A-0000-1000-8000-00805F9B34FB` | Primary | 设备信息 |
| PnP ID | `00002A50-0000-1000-8000-00805F9B34FB` | `READ \| INDICATE` | `01 05 0E 00 0A 02 40`（Vendor ID Source=0x01，Vendor ID=0x0E05，Product ID=0x0A00，Product Version=0x4002） |

**HID Service（HOGP）**

| 项目 | UUID | 属性 | 值/说明 |
|---|---|---|---|
| Service | `00001812-0000-1000-8000-00805F9B34FB` | Primary | HID |
| HID Information | `00002A4A-0000-1000-8000-00805F9B34FB` | `READ`（internal dynamic） | `11 01 00 01`（bcdHID=0x0111，bcdDevice=0x0100；仅 4 字节，无 Country Code/Flags 字段） |
| Report Map | `00002A4B-0000-1000-8000-00805F9B34FB` | `READ`（internal dynamic） | 按对端系统返回 Android / iOS 两套描述符 |
| HID Control Point | `00002A4C-0000-1000-8000-00805F9B34FB` | `WRITE` | 挂起/退出挂起 |
| Input Report #1 | `00002A4D-0000-1000-8000-00805F9B34FB` | `READ \| NOTIFY` | Digitizer（触摸），Report ID=1，Report Reference 描述符 `0x2908` |
| Input Report #2 | 同上 | `READ \| NOTIFY` | Keyboard，Report ID=2（描述符存在，但当前 report map 未包含键盘） |
| Input Report #3 | 同上 | `READ \| NOTIFY` | Consumer（音量等），Report ID=3 |
| Input Report #4 | 同上 | `READ \| NOTIFY` | Mouse 控制（按键/滚轮/横向），Report ID=4 |
| Input Report #5 | 同上 | `READ \| NOTIFY` | Mouse 坐标（X/Y），Report ID=5 |

Report Reference 描述符（`0x2908`）值依次为：

```
#1: 01 01      #2: 02 01      #3: 03 01      #4: 04 01      #5: 05 01
     ^^ ^^
     |  Report Type = 1（Input Report）
     Report ID
```

Report Map 实际内容（`report_map_ios[]` / `report_map_android[]`）：

| Report ID | 出现在哪套 Map | 用途 | 关键定义 |
|---|---|---|---|
| 1 | iOS | Digitizer（Pen/Finger） | Tip Switch、In Range、Contact ID、X/Y（0~4095，16bit） |
| 3 | iOS + Android | Consumer Control | Volume Increment / Decrement（位域） |
| 4 | iOS + Android | Mouse 控制 | 5 个按键位 + wheel + AC Pan |
| 5 | iOS + Android | Mouse 坐标 | X/Y 各 12bit，范围 -2047~2047 |
| 8 | iOS | Feature | Contact Count，Logical Max=5 |

> Android 版 Report Map 只包含 Report 3/4/5；Digitizer（1、8）只在 iOS 版中包含。

HID 相关上报 API（`ble_hid_service.h`）：

- 队列：`ble_hid_task_enqueue()` / `_delay()`、`ble_hid_service_proc()`、`ble_hid_task_get_cnt()`
- 触摸：`ble_hid_send_touch_cmd[_delay](touch, id, x, y)`
- 鼠标：`ble_hid_send_mouse_control(click, wheel, acpan)`、`ble_hid_send_mouse_location[_delay](x, y)`
- 键盘：`ble_hid_send_keyboard_cmd(modifier, key_code)`
- 消费类：`ble_hid_send_consumer_cmd(cmd)`
- 场景：`ble_hid_event_selfie(msg)`、`ble_hid_event_tiktok(msg)`
- 对端识别：`ble_hid_peer_device_type_get()`、`ble_hid_peer_device_is_ios()`

所有 Input Report 的 `client_config` 初值都是 `GATT_CLIENT_CONFIG_NOTIFY(1)`；主机写 CCCD 后，`hid_report_write_callback()` 会把连接参数更新为 `interval=9(11.25ms), latency=12, timeout=500`。

#### (5) BLE FOTA 服务（当前关闭，`LE_AB_FOT_EN=0`）

`app_blue_fit.c:166-202`、`app_ab_link.c:115-142`。

| 项目 | UUID | 属性 | 说明 |
|---|---|---|---|
| Service | `0000FF12-0000-1000-8000-00805F9B34FB` | Primary | APP/FOTA 服务 |
| FF13 | `0000FF13-0000-1000-8000-00805F9B34FB` | `WRITE` | 预留（当前无回调） |
| FF14 | `0000FF14-0000-1000-8000-00805F9B34FB` | `NOTIFY` | FOTA 应答通道 |
| FF15 | `0000FF15-0000-1000-8000-00805F9B34FB` | `READ \| WRITE_WITHOUT_RESPONSE` | FOTA 数据入口 |

FOTA 数据：`gatt_callback_fota()` → `fot_app_connect_auth()` 鉴权 → `fot_recv_proc()`；应答：`ble_fot_send_packet()` → notify FF14。

### 4.2 `APP_AB_LINK` 模式的服务（另一种可选配置）

`app_ab_link.c:100-142`、`272-330`。

| 服务 | UUID | 特征值 | 属性 | 说明 |
|---|---|---|---|---|
| Test Service | `0000FF10-0000-1000-8000-00805F9B34FB` | `FFF1` | `NOTIFY \| WRITE` | 旧版 APP 通道；收发都用该 handle |
| APP Service | `0000FF12-0000-1000-8000-00805F9B34FB` | `FF13` | `WRITE` | 手机→设备 |
| | | `FF14` | `NOTIFY` | 设备→手机（同时用于 FOTA 应答） |
| | | `FF15` | `READ \| WRITE_WITHOUT_RESPONSE` | FOTA 数据（`LE_AB_FOT_EN`） |

- 发送：`ble_app_ab_link_send_packet()` → `ble_tx_notify(gatts_tests_base.handle, ...)`
- 接收：`ble_app_ab_link_process()` → `ble_app_ab_link_rx_callback()` → `bt_spp_cmd_process(ptr, size, 1)`
- Notify 缓冲池：10 × 256B

---

## 五、GATT Server 构建 API（`api_ble.h`）

| 接口 | 说明 |
|---|---|
| `ble_gatts_init(profile_table, size, cb_info_table, max_att)` | 初始化 GATT 表；SDK 中由 `ble_init_att()` 调用，传入 `LE_ATT_NUM=45` |
| `ble_gatts_service_add(type, uuid, uuid_type, *handle)` | 添加 Primary/Secondary/Include 服务 |
| `ble_gatts_characteristic_add(uuid, uuid_type, props, *att_handle, *cb_info)` | 添加特征值（含 CCCD） |
| `ble_gatts_descriptor_add(uuid, props, *att_handle, *cb_info)` | 添加描述符 |
| `ble_gatts_attribute_add(data, *att_handle)` | 直接添加原始属性（HID Report Reference 用此接口） |
| `ble_gatts_inlcude_service_add(...)` | 添加 Include 服务 |
| `ble_gatt_init_att_info(handle, cb_info)` | 绑定回调信息 |
| `ble_gatts_profile_mg_alloc_att_num_check(num)` | 检查剩余属性条数 |

相关数据结构：

```c
typedef int (*ble_gatt_callback_func)(uint16_t con_handle, uint16_t handle,
                                      uint32_t offset, uint8_t *ptr, uint16_t len);

typedef struct {
    uint16_t client_config;                  // CCCD 默认值
    uint16_t value_len;
    ble_gatt_callback_func att_write_callback_func;
    ble_gatt_callback_func att_read_callback_func;
    uint8_t *value;
} ble_gatt_characteristic_cb_info_t;

typedef struct { uint16_t props; uint8_t type; const uint8_t *uuid; } gatts_uuid_base_st;
```

属性位（`props`）：

| 宏 | 值 | 含义 |
|---|---|---|
| `ATT_BROADCAST` | 0x01 | 广播 |
| `ATT_READ` | 0x02 | 可读 |
| `ATT_WRITE_WITHOUT_RESPONSE` | 0x04 | 无响应写 |
| `ATT_WRITE` | 0x08 | 可写 |
| `ATT_NOTIFY` | 0x10 | Notify |
| `ATT_INDICATE` | 0x20 | Indicate |
| `ATT_AUTHENTICATED_SIGNED_WRITE` | 0x40 | 签名写 |
| `ATT_EXTENDED_PROPERTIES` | 0x80 | 扩展属性 |
| `ATT_DYNAMIC` | 0x100 | 动态值（内部） |
| `ATT_UUID128` | 0x200 | 128bit UUID（内部） |
| `ATT_AUTHENTICATION_REQUIRED` | 0x400 | 需认证 |
| `ATT_AUTHORIZATION_REQUIRED` | 0x800 | 需授权 |

CCCD 默认值：`GATT_CLIENT_CONFIG_NOTIFY=1`、`GATT_CLIENT_CONFIG_INDICATE=2`。
GATTS 返回码：`BLE_GATTS_SUCCESS(0)`、`SRVC_TYPE_ERR(1)`、`SRVC_RULES_ERR(2)`、`SRVC_PROPS_ERR(3)`、`SRVC_ATT_FULL_ERR(4)`、`SRVC_PROFILE_FULL_ERR(5)`。

---

## 六、连接、广播与数据发送 API

| 接口 | 说明 |
|---|---|
| `ble_get_status()` | `LE_STA_STANDBY / LE_STA_ADVERTISING / LE_STA_CONNECTION` |
| `ble_is_connect()` / `ble_is_connected()` | 是否已连接（后者为 BSP 宏，读 `ble_cb.ble_connected`） |
| `ble_disconnect()` | 断开连接 |
| `ble_update_conn_param(interval, latency, timeout)` | 更新连接参数（单位 1.25ms / 10ms） |
| `ble_get_conn_interval/latency/timeout()` | 读取当前连接参数 |
| `ble_get_gatt_mtu()` / `ble_exchange_mtu_request()` | MTU 查询/发起交换 |
| `ble_txpkt_init_with_pool(send_func, pool, total, buf_size)` | 初始化 notify 发送池 |
| `ble_tx_notify(att_handle, buf, len)` | 发送 Notify |
| `ble_send_kick()` | 触发协议栈发送 |
| `is_le_buff_full(rsvd_num)` | 发送缓冲是否将满（可预留 N 个给高优先级通道） |
| `ble_send_sm_req()` / `ble_send_sm_req_for_android()` | 发起配对/加密请求 |
| `ble_get_local_bd_addr(addr)` | 获取本机 BLE 地址 |
| `bsp_change_bt_mac()` | 按 `ble_get_local_bd_addr()` 重置地址 |
| `ble_bt_connect()` | 一键双连（`LE_SM_SC_EN`） |
| `user_common_ble_send(buf, len, send_func)` | 按 MTU 自动分包发送 |

BLE 事件（`ble_emit_notice()` 内部分发）：

| 事件 | 说明 |
|---|---|
| `LE_NOTICE_CONNECTED` | 连接成功（之后 `msg_enqueue(EVT_READY_EXCHANGE_MTU)`） |
| `LE_NOTICE_DISCONNECT` | 断开，`ble_txpkt_init()` 重建发送池 |
| `LE_NOTICE_CONN_PARAM_UPDATE` | 参数更新 |
| `LE_NOTICE_DATA_LEN_CHANGE` | 收发长度变化 |
| `LE_NOTICE_CLINET_CFG` | 主机写 CCCD → `ble_app_client_cfg_callback()` |
| `LE_NOTICE_ANCS_CONN_EVT` / `LE_NOTICE_AMS_CONN_EVT` | ANCS / AMS 连接状态 |
| `LE_NOTICE_INDICATION_COMPLETE/TIMEOUT` | Indicate 完成/超时 |

---

## 七、ANCS / AMS（iOS 通知与音乐，客户端角色）

| 接口 | 说明 |
|---|---|
| `ble_ancs_start()` / `ble_ancs_stop()` | 发起/断开 ANCS 客户端连接（不要与 `ble_bt_connect()` 交叉使用） |
| `ble_ancs_remote_action(uid, opcode)` | 通知动作：`0` 确认（接听）、`1` 否定（拒接） |
| `ble_ams_remote_ctrl(opcode)` | `0` 播放、`1` 暂停、`2` 播放/暂停、`3` 下一曲、`4` 上一曲、`5` 音量+、`6` 音量- |
| `ble_ams_sta_update_cb_reg/unreg()` | AMS 状态更新回调注册/反注册 |
| `ble_ams_var_init()` | AMS 变量复位 |
| `ble_ancs_is_connected()` / `ble_ams_is_connected()` | 连接状态宏 |

AMS 状态枚举：暂停、播放、回退、快进、音量、歌名、艺术家、专辑、播放器名（`bsp_ams.h`）。

---

## 八、手机 APP 协议与业务接口

### 8.1 通道与解析

| 接口 | 说明 |
|---|---|
| `app_protocol_tx(buf, len)` | `APP_BLUE_FIT` 下行发送（自动填序号） |
| `ble_uart_service_write(buf, len)` | AB 协议解析入口 |
| `ab_app_sync_info()` | 同步设备数据（主机打开 CCCD 时调用） |
| `ab_app_tx_battery(value, charge)` | 电量上报 |
| `ab_app_tx_search_phone(en)` | 查找手机 |
| `ble_app_ab_link_send_packet(buf, len)` | `APP_AB_LINK` 通道发送 |

### 8.2 业务命令处理（`app_ab.h`，节选）

| 分类 | 典型接口 |
|---|---|
| 设备属性 | `ble_uplode_battery()`、`ble_get/set_screen_brightness()`、`ble_get/set_unit_type()`、`ble_get/set_not_disturb()`、`ble_get/set_universal_switch()`、`ble_get/set_social_switch_list()` |
| 个人信息 | `user_info_get()` / `user_info_set()` |
| 闹钟/提醒 | `ble_upload_alarm_data()`、`alarm_clock_set/edit/delete`、`ble_upload_remind_data()`、`ble_set_interval_remind()`、`ble_set_sedentary_remind()` |
| 音乐 | `ble_set_music_state()`、`ble_set_music_data()`、`ble_set_music_vol()` |
| 拍照 | `ble_app_camera_control(cmd)` |
| 联系人 | `contact_name_set()`、`contact_number_set()`、`contact_delete_all()` |
| 运动 | `ble_get/set_daily_goals()`、`ble_upload_sport_online()`、`ble_sport_record_upload()`、`ble_step_data_del()` |
| 睡眠 | `ble_get/set_sleep_time()`、`ble_get_sleep_data()`、`ble_upload_sleep_data()`、`ble_sleep_data_del()` |
| 健康 | `ble_upload_hr_data()`、`ble_upload_hrv_data()`、`ble_get/set_auto_hr_interval()`、`ble_get_hr_interval_range()`、`ble_realtime_measure_upload()`、`ble_interval_measure_upload()` |
| 固件 | `watch_diy_transmit_rsp()`、`fot_recv_proc()` |

---

## 九、BLE OTA（FOTA）

`bt_fota.h`：

| 接口 | 说明 |
|---|---|
| `bsp_fot_init()` | 初始化 FOTA |
| `fot_recv_proc(buf, len)` | 处理 FOTA 数据 |
| `bsp_fot_process()` | 轮询处理 |
| `fot_update_pause()` / `fot_update_continue()` | 暂停/继续升级 |
| `is_fot_start()` | 是否正在升级 |
| `bsp_fot_is_connect()` | FOTA 通道是否连接 |
| `fot_app_connect_auth(buf, len)` | APP 连接鉴权 |
| `fot_ble_connect_callback()` / `fot_ble_disconnect_callback()` | BLE 连接/断开回调 |
| `fot_spp_connect_callback()` / `fot_spp_disconnect_callback()` | SPP 通道回调（经典蓝牙） |

开启 `LE_AB_FOT_EN` 后，`att_get_max_mtu()` 返回 512，FF15 收数据、FF14 发应答。

---

## 十、注意事项

1. **属性条数上限**：`LE_ATT_NUM=45`，每增加一个特征值会占用 handle + CCCD + 描述符。启用 HID（约 12+ 条）和 FOTA 时需核算，超限会返回 `BLE_GATTS_SRVC_ATT_FULL_ERR(4)`。
2. **handle 不固定**：所有 handle 都是运行时分配，必须用 `ble_gatts_characteristic_add()` 返回的 `handle` 发 notify，不能写死。
3. **当前工程只注册 UART 服务**：HID、FOTA、Service Changed、支付宝服务均被配置关闭；如需 HID 遥控/拍照，先把 `LE_HID_EN` 改为 1 并 Clean + Rebuild。
4. **MTU 与分包**：默认按 `ble_get_gatt_mtu()` 分包；`ble_app_ab_link` 的 notify 池为 10×256，`app_blue_fit` 默认 4×69（`SECURITY_PAY_EN` 时 4×110）。
5. **`APP_BLUE_FIT` 广播中的 MAC 做了 `^0xAD` 混淆**，且扫描响应里带 0x3802 Service Data（6 字节地址）；APP 端解析时需按此格式处理。
6. **设备名**：GAP 名称来自 `xcfg_cb.le_name`（默认 `BT-CS32S123`），扫描响应名称可被其覆盖。
7. **`app_blue_fit.c:147-148` 存在重复定义** `alipay_gatts_tx_base`（同一变量声明两次），当前 `SECURITY_PAY_EN=0` 未参与编译；启用支付宝功能前需先修掉。
8. **HID Report Map 按对端系统切换**：iOS 与 Android 两套描述符由 `ble_hid_peer_device_is_ios()` 选择，主机读取 `0x2A4B` 时返回不同内容。
9. **连接参数**：HID 触摸/鼠标 CCCD 被写后会主动请求 `interval=9(11.25ms), latency=12, timeout=500`；与 SCO 同时连接时会调整为 `380/0/500`。
