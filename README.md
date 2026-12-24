# CxChainLayer — CAXA 链选三件套插件（最终版 v22）

> CAXA CAD 电子图板 2024 x64 · CRX 二次开发 · dxf2cnc 前处理工具
> 开发笔记（环境配置、SDK 文档/示例地图、导出表实况、演进史）见上一级目录 `../PROJECT_MEMORY.md`；
> 原始需求全文见 `../caxa插件开发需求.md`。

点一条相连边 → **立即**整条串链染红 → 可继续点选并集 → 右键确认 → 基点 →
整组移动 / 多点复制 / 弹窗改图层。三个命令共用同一套「拾取 → 串链 → 确认」流程。

---

## 1. 命令

| 命令 | 全局名 | 作用 |
|---|---|---|
| `cxchain` | `CXCXCHAIN` | 链选改图层（对话框，模式 A/B） |
| `chainmove` | `CXCXMOVE` | 链选移动（整组原位搬走） |
| `chaincopy` | `CXCXCOPY` | 链选复制（多放置点，原图保留） |
| `cxcxtol` | `CXCXTOL` | 端点容差（默认 0.01 图形单位） |
| `cxcxpreview` | `CXCXPREVIEW` | 预览开关（默认开） |
| `cxcxsel` | `CXCXSEL` | 拾取模式：逐条（默认）↔ 选择集框选 |

## 2. 使用流程

1. 输入 `cxchain` / `chainmove` / `chaincopy`。
2. 点一条边（直线/圆弧/圆/多段线）——**整条相连链立即变红**。
3. 可继续点其它边把别的链并入；右键/回车确认，ESC 取消（未选时）。
4. 指定基点（原生对象捕捉）：单连通轮廓有跟随预览，多连通轮廓回退为直接取点。
5. `chainmove`：点目标点整组搬走；`chaincopy`：连续点放置点，右键结束。
6. `cxchain`：弹图层对话框 → 选/输图层 → 确定。勾选**模式 B**（默认勾选、记住会话选择）
   会同时套用目标图层的颜色/线型/线宽。

**注意**：
- 模式 B 是"套用图层当前值"——之后改图层颜色，图元不会自动跟随，需重跑 `cxchain`。
- 已选图元后按 ESC 会被当作确认（SDK 把右键与 ESC 映射为同一返回值）。
- 带对角线分叉的轮廓没有跟随预览（单折线画不出分叉图形），移动/复制结果不受影响。

## 3. 编译

- MSBuild：`D:\BuildTools\MSBuild\Current\Bin\MSBuild.exe`
- 命令行：

```bat
D:\BuildTools\MSBuild\Current\Bin\MSBuild.exe CxChainLayer.vcxproj ^
  /p:Configuration=Release /p:Platform=x64 /p:TargetName=CxChainLayer_v22
```

- 或用 VS Code 任务 / 双击 `build.bat`。
- 产物：`bin\x64\Release\CxChainLayer_v22.crx`（101,888 B）。
- 依赖运行库：Crx/CrxDb/CrxEdApi/CrxGe/CrxUi + mfc140u（CAXA 自带）。

## 4. 加载（已配置开机自动加载）

部署方式（2026-12-22 实测有效）：`D:\Program Files\CAXA\Modules\CxAutorun.cx`
指向 Modules 目录下的 `CxChainLayer_v22.crx`，文件代码编辑增加一行指向路径，并把文件'CxChainLayer_v22.crx' 放到 Modules 目录下。

```bat
<?xml version="1.0" encoding="utf-8"?>
<Modules>
<!-- SAMPLE
  <File Template ="ID_DFT_TMPL">YOURPATH\Sample.crx</File>
 -->
  <File Template="ID_DFT_TMPL">D:\Program Files\CAXA\Modules\CxChainLayer_v22.crx</File>
</Modules>

```

启动日志应出现：`dll: attach` → `On_kInitAppMsg` → 工具条/Ribbon 就绪。

- **换版本**：替换 Modules 里的 crx 文件，并同步修改 `CxAutorun.cx` 中的路径行。
- **手动加载/卸载**：模块管理器；注意同会话重复加载同名模块会报 0x80070057。


## 5. 排障

日志：`%TEMP%\cxchain_trace.log`。关键行：

```
mark: marked=N byLayerReadback=M raw0..=a,b,c,d   串链染红（M=随层状态图元数）
apply ok=N failed=0 layer=...                     改层结果
preview: polyline verts=N / branched / jump       预览状态
cmd[chainmove]: end moved=N delta=(dx,dy)         变换结果
```

已知边界：
- 多连通/分叉轮廓无跟随预览（结果正确）；
- 模式 B 是快照式套用（非随层跟随）；
- 无事务管理器版本，大批量操作前建议先存盘。

## 6. 源码结构

```
ChainEngine.*   端点连通链算法（纯 C++，可单测）
ChainPick.*     采集 + 拾取 + 串链 + 染红/还原 + 锁定检查
ChainJig.*      单连通预览（临时多段线 + 接缝校验）
TransformCmd.cpp  链选移动 / 链选复制
ChainCmd.cpp      链选改层（模式 A/B）
LayerDialog.*    改层对话框
LayerUtil.*      图层表读写
CrxEntryPoint.cpp 入口 + 命令注册 + 工具条
CxTrace.*        日志
```

SDK 导出实况、行为坑清单、演进史：见 `../PROJECT_MEMORY.md` §4/§6/§7。
