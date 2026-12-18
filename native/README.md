# NoC Tool · Linux x86-64

运行单文件即可。默认地址为 127.0.0.1:8765。在 fnOS 以普通用户运行：

    ./noc-tool --bind 192.168.5.100 --port 8765

本服务面向可信局域网，无登录和 TLS。请勿直接转发到公网。拓扑保存在当前标签页，可通过 JSON 备份。默认参数为 --threads 4 --max-sessions 64 --timeout 1200，超时单位为秒。各会话独立推进。页面退出时尝试释放会话，后台定期回收空闲会话。重启会清空仿真进度。

## 开发

在本目录下准备 nlohmann/json.hpp 3.11.3（包含该版本的 nlohmann 头文件目录），使用 GCC 12 或兼容工具链运行 bash embed.sh，输出 noc-tool。网页资源由脚本嵌入，无需安装 Python 或 Node 即可运行。测试可选用 python3 smoke.py http://127.0.0.1:8765 。

kernel.hpp 为仿真核心，model.hpp 负责脚本解析、VC 路由和流量计划，main.cpp 提供 HTTP 和会话管理。index.html、routing.js、traffic.js、view.inc 和 client.inc 是界面源码。只有页面和界面脚本会经 HTTP 提供。用户自己填写的路由程序仍可在自己的页面和 JSON 中看到。

## 端口仲裁

每周期每个物理输入最多读出一个 Flit，每个物理输出最多发送一个 Flit。多个 VC 共用输入读口。按轮换顺序尝试授权，输出阻塞不占用输入读口。不同输入可以并行访问不同输出。读写独立，采用周期开始时的可用空间。输入和输出仲裁在同一仿真周期完成。
