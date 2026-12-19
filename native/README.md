# NoC Tool · Linux x86-64

运行单文件即可。默认地址为 127.0.0.1:8765。在 fnOS 以普通用户运行：

    ./noc-tool --bind 192.168.5.100 --port 8765

本服务面向可信局域网，无登录和 TLS。请勿直接转发到公网。拓扑保存在当前标签页，可通过 JSON 备份。默认参数为 --threads 4 --max-sessions 64 --timeout 1200，超时单位为秒。各会话独立推进。页面退出时尝试释放会话，后台定期回收空闲会话。重启会清空仿真进度。

## 开发

在本目录下准备 nlohmann/json.hpp 3.11.3（包含该版本的 nlohmann 头文件目录），使用 GCC 12 或兼容工具链运行 bash embed.sh，输出 noc-tool。网页资源由脚本嵌入，无需安装 Python 或 Node 即可运行。测试可选用 python3 smoke.py http://127.0.0.1:8765 。

kernel.hpp 为仿真核心，model.hpp 负责脚本解析、VC 路由和流量计划，main.cpp 提供 HTTP 和会话管理。index.html、routing.js、traffic.js、view.inc 和 client.inc 是界面源码。只有页面和界面脚本会经 HTTP 提供。用户自己填写的路由程序仍可在自己的页面和 JSON 中看到。

## 端口仲裁

每个输入 VC 每周期最多读出一个 Flit，每个物理输出每周期最多发送一个 Flit。同一物理输入的不同 VC 可以同时向不同物理输出发送。同一物理输出上的多个 VC 仍需仲裁。端点每条输入链路每周期最多接收一个 Flit。

## 坐标路由

node.x、node.y 为当前路由器坐标，pkt.src.x、pkt.src.y 和 pkt.dst.x、pkt.dst.y 分别为源和目的端点坐标。画布左下角为 (0,0)，初始页为 1000 × 600，沿四边自动扩页，X、Y 范围为 -65535 至 65535。拖动或在侧栏输入均会更新路由坐标。旧 JSON 按画布位置重新计算坐标。

## 端点接收与反压

在端点侧栏设置持续、周期、随机、突发、停止或自定义接收。每条物理输入链路独立判定，按成功消费的 Flit 计数。策略与输入等待输出依赖同时满足才能消费。暂停期间缓冲仍可入队，满后反压。自定义规则按行匹配，例如 if (input.vc == 1) return cycle % 5 == 0; 。未命中时暂停。
