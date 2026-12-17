# 周期仿真与 C++ 导出

在画布下方进入「周期仿真」。载入示例会覆盖当前浏览器保存的拓扑，请先导出 JSON。示例为 E0 经 Credit 链路到 R0，再经 Valid/Ready 链路到 E1。设置仿真周期 12、注入间隔 2、注入周期数 6，运行后应得到注入 3、送达 3、在途 0。单步执行一个周期，暂停后可继续。修改参数或保存拓扑会重置运行状态。

选择「生成 C++」后下载 topology.cpp。该文件包含内核、当前拓扑和运行参数，无第三方运行库依赖。从初始空队列开始运行，不包含浏览器中的中途状态。

```sh
g++ -std=c++17 -O2 topology.cpp -o noc-sim
./noc-sim > result.txt
```

第一行给出周期、注入、送达及连续无进展周期数。后续 CSV 每行对应一个链路通道，包含占用、空余、累计传入、释放和阻塞周期。

## 建模约定

- 每个 Flit 独立。按周期开始时的队列状态仲裁，再统一提交。链路最多每周期一个 Flit。下游 VC 的深度决定容量，上游可用 Credit 等于空位数，释放的空间下一周期可见。没有额外的链路和 Credit 返回延迟。
- 无 VC 的 Valid/Ready 有一个寄存槽。共享 Ready 采用保守策略，任意 VC 满则整条链路暂停。独立 Ready 仅检查目标 VC。
- 默认从端点的非响应输出尝试注入，也可选择一条物理链路直接注入。自周期 0 开始按间隔尝试，注入周期数为 0 表示持续尝试。转发优先于注入。受阻的注入机会不排队。
- 每周期轮换规则扫描起点，按输入 VC 和输出物理链路互斥授权。一个输入的多个映射是备选方向，不复制 Flit。无路由的路由器输入保持占用，端点无转发或响应规则时消费输入。
- 输入等待输出检查全部指定输出是否有空间，不预留空间。输出等待输入将一个输入转换为一个响应，和普通转发一起仲裁。响应输出不自动注入。未建模多请求汇聚、广播、目的地址、包级 VC 分配及处理延时。
- 红色表示上周期队列非空且未释放。存在在途数据并连续至少 16 周期无进展时提示可能死锁。它无法证明死锁，也可能漏掉局部死锁。
- 单次最多 65536 条转换和依赖。Credit 未配置 VC 的链路会被跳过。当前内核是独立简化模型，不读取 BookSim 配置。

## 构建与测试

网页通过 HTTP 加载同源文件。public/simulation.js 将相同的通道和规则列表传给 WebAssembly 和 C++ 生成器。修改 public/simulator.cpp 后在仓库根目录用 Zig 0.13.0 重建并提交 wasm 文件。

```sh
zig c++ -target wasm32-freestanding -std=c++17 -O2 -nostdlib -fno-exceptions -fno-rtti -Wl,--no-entry -Wl,--export=channel -Wl,--export=relation -Wl,--export=step -Wl,--export=statValue public/simulator.cpp -o public/simulator.wasm
node tests/test-sim.cjs
```
