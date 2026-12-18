## C++ 多人版快速启动

Linux x86-64 可以直接使用仓库中的静态二进制。每人独立编辑和仿真。默认监听全部 IPv4 网卡，仅在可信局域网使用，服务没有登录或 HTTPS。

```bash
./noc-tool.sh
./noc-tool.sh status
./noc-tool.sh restart --threads 4 --max-sessions 64 --timeout 1200
./noc-tool.sh stop
```

访问 http://服务器IP:8765 。只在本机使用可执行 `./noc-tool.sh --bind 127.0.0.1`。默认后台运行，日志及 PID 存在 .run/。端口用作实例标识，改端口后请在 status、stop 和 restart 时也指定相同的 --port。重启不自动记忆上次参数。前台调试使用 `./noc-tool.sh foreground`。

| 参数 | 环境变量 | 默认值 |
|---|---|---|
| --bind | NOC_BIND | 0.0.0.0 |
| --port | NOC_PORT | 8765 |
| --threads | NOC_THREADS | 4 |
| --max-sessions | NOC_MAX_SESSIONS | 64 |
| --timeout | NOC_TIMEOUT | 1200 秒 |

命令行覆盖环境变量。NOC_RUN_DIR 可指定运行目录。NOC_BIN 可指定其他可执行文件。可把本机默认监听地址写入 .run/bind，命令行和环境变量优先。已占用 8765 时可用 `./noc-tool.sh --port 8766` 另开实例。

- bin/linux-x86_64/noc-tool 为当前多人版。native/ 包含 C++ 源码、内嵌网页、构建和测试，详见 [开发说明](native/README.md)。在仓库根目录执行 `(cd native && bash embed.sh)`，再执行 `NOC_BIN="$PWD/native/noc-tool" ./noc-tool.sh --port 8766` 测试新构建。
- public/ 保留历史 WebAssembly 版本，包含可下载的内核源码。部署 C++ 版时只启动二进制，无须另行发布静态目录。
- 多人版保留旧内核随机数兼容逻辑。尚未在 CentOS 7 实机验证。旧版专用兼容构建未包含本次线程池升级，保存在 bin/legacy/。

---


# linson-NoC-tool

在浏览器里编辑 NoC 拓扑，为每条连线配置虚通道（VC），在路由器上配置转换关系。模型可以保存为 JSON，之后重新导入继续编辑。

在局域网打开 [NoC 拓扑编辑器](http://192.168.5.100:8765/)。

## 功能与操作

| 功能 | 操作 |
| --- | --- |
| 生成或编辑拓扑 | 生成 Mesh，或手动增删、移动路由器或端点，并连接有向链路。 |
| 配置链路 VC | 双击连线，或从右侧链路列表点击「配置 VC」。同一条连线可以保存多个数字编号，每个编号独立设置缓冲深度（flit）和备注。 |
| 配置路由器转换 | 双击路由器，从进线和出线中分别选择链路与 VC，再添加转换。多条转换可以共用输入或输出。 |
| 保存与恢复 | 编辑进度保存在浏览器。可以导出 JSON 并重新导入。 |

双击链路可选择 Credit 或 Valid/Ready。Valid/Ready 未配置 VC 时在转换区显示为「单通道」；配置 VC 后可选择共享 Ready 或按 VC 独立 Ready。

一条有向链路只配置一份 VC 列表。这份列表在起点路由器作为输出候选，在终点路由器作为输入候选。删除某条链路的 VC 会移除引用该编号的转换。

端点以 E 开头，路由器以 R 开头。两者使用相同的数据结构和编辑操作。端点可通过有向连线描述流量来源或去向。

## JSON 文件

| 字段 | 内容 |
| --- | --- |
| `schema_version` | 当前为 3 |
| `routers[]` | 节点编号、类型 `kind`（`router` 或 `endpoint`）、画布位置和 `vc_mappings` 转换规则 |
| `links[]` | 链路编号 `id`、两个端点 `from` 和 `to`、流控 `flow_control`、可选的 `ready_scope`、VC 编号 `vc_ids`、按 VC 编号索引的深度 `vc_depths` 及可选备注 `vc_notes` |
| `vc_mappings[]` | 输入链路 `from_link` 和编号 `in_vc`，输出链路 `to_link` 和编号 `out_vc`，Valid/Ready 单通道的编号使用 `null` |

旧版输入端口的 VC 配置会迁到对应的连线。旧版链路统一深度会复制给该链路上的每个已有 VC。没有物理入线的旧本地注入配置由 `legacy_local` 保留，可通过实际连线重新建立转换。

## 待补充
- 
- 希望增加的拓扑生成方式
- 希望增加的端口或 VC 配置项：每个路由器可以双击打开，里面可以填写vc转换，因为经过路由器的时候，vc可能会发生合并或者拆分等行为。
- 希望改进的画布操作和显示方式，画布自适应大小。
