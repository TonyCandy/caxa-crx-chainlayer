# 项目记忆 · CAXA CRX 插件（CxChainLayer）

> **新会话/重启项目读我**：§0 知道这是啥 → §1/§1.5 环境怎么配、文档在哪 →
> §5 代码怎么组织 → §6 哪些接口能用 → §9 怎么加功能。
> 用途：给后续开发**其它功能**留的现场笔记。凡是「实测结论、环境路径、踩过的坑、约定」都记在这里。
> 维护约定：每次得出新接口结论或改变构建方式，更新本文并在"变更记录"追加一条。

最后更新：2026-12-22（v22 定版）

---
## 最初的开发需求
### 最初的要求

CAXA 二次开发小脚本，实现 “点一条相连边，自动全选闭合链，然后弹出改图层”。
这个需要查看那些文档，遵守哪些规范？
另外还有更好的修改图层的插件吗？

一、要查看哪些文档
CAXA 现在主流是 CRX（新版），老版本叫 EBADS / EBA 插件；部分版本还支持 LISP 脚本快速小工具
CAXA数...
。
安装目录自带（优先） CAXA 安装目录\CRX\：SDK 头文件、库、示例工程、CRX 帮助文档（CHM/PDF），里面包含拾取、图元遍历、图层修改、对话框、菜单注册。老版在 EBADS 文件夹。
重点看：拾取交互、图元数据库访问、曲线几何、邻接判断、图层管理 API。
注意：官方原生 API 不一定直接暴露“一键链拾取”，很多时候要自己写端点匹配遍历连通环。
官方在线帮助 help.caxa.com 对应版本在线手册，基础概念：图层、图元、拾取、应用程序管理器、插件加载流程
CAXA
。
示例代码 找“拾取单个图元、遍历图形、修改对象属性、弹出对话框”样例；用来实现：点选一条线 → 沿着端点连通搜索整条环 → 选中集合 → 弹出图层选择框。
版本差异说明 不同年份 CRX 接口有变动；2023/2024/2025 不能直接照搬老 2013 代码。
轻量备选：LISP，如果你的版本支持，可以写简单连通拾取+改层，门槛低，但复杂几何容错弱。
进阶：C# / C++ CRX 插件，稳定、适合长期给 CNC 流程用。
二、遵守的规范
插件生命周期规范 注册命令、菜单、工具栏；退出时释放资源、取消注册，避免 CAXA 内存泄漏、崩溃；使用官方的应用程序管理器加载/卸载。
图形数据库规范 不要直接硬改数据库，遵循事务：先拾取、校验图元有效、未锁定/冻结；修改图层属性使用官方属性接口，不要底层乱写。
连通判断：设置合理端点容差（适合图纸微小间隙，适配你的 dxf2cnc），不要把交叉无关线条串进来。
区分：直线、圆弧、多段线；多段线本身是单图元，直接处理，不用再遍历。
拾取交互规范 拾取时遵守 CAXA 拾取过滤，过滤文字、标注、填充；给用户反馈（高亮选中轮廓）；ESC 可以随时取消。
图层规范（贴合你 dxf2cnc） 修改前先判断目标图层是否存在；不存在时可以自动新建；图层名称、颜色按你自己加工约定（CUT_OUT、HOLE 等）；不要随意修改图层本身的全局样式，只修改图元所属图层。
兼容性、健壮性 处理异常：断线、自相交、重叠线、块内部图元（块里的线不能直接改，需要先提示）；操作前备份判断，防止误改装配图。
分发规范 正版 CAXA 二次开发，遵守数码大方许可协议；插件只供自己内部使用，商用分发要走对应的开发合作。

CAXA 原生链拾取是命令内拾取模式，不是自由选择模式；如果官方 CRX 没有开放内置链拾取接口，你就要自己写几何邻接遍历算法，这个是该脚本最容易出 bug 的地方（间隙、交叉线、重叠端点）。
如果你想要，我可以给你一份 LISP 版本原型思路，先测试“点一条线，自动串闭合环，改图层”，验证效果，再决定要不要升级成 CRX 插件。

写个插件实现功能，
CAXA 二次开发小脚本，实现 “点一条相连边，自动全选闭合链或相连线串，右键确定，然后弹出改到哪个图层”。

## 变动下的最终需求

一、背景与总目标
给 CAXA 电子图板 2024 x64 写 CRX（C++）插件，作为 dxf2cnc 前处理工具：把 DXF 里的轮廓点选成整条链，便于后续批量换层、移动、复制，最终产出真机可用的加工程序。只用图元自身的图层与几何，不修改图层表里的全局样式定义。

二、三个命令（一组）

命令	作用
cxchain	链选改图层（原有基础）
chainmove	链选移动
chaincopy	链选复制
三者共用同一套「拾取 → 串链 → 高亮 → 右键确认」流程。

三、通用前置规则
1. 拾取：提示「请拾取轮廓上任意一条边」，鼠标点一条曲线（直线、圆弧均可）。
2. 连通链算法：沿用已有链遍历逻辑，统一端点容差（cxcxtol，默认 0.01）；过滤文字、标注、填充、块内图元；识别整条连通轮廓，实时高亮整套链。
3. 校验判断：拾取失败、断线、自相交、图元锁定或冻结时弹窗提示并退出命令；支持按 ESC 随时取消。
4. 确认环节：链选并高亮完成后提示「右键确认选中该轮廓链」，右键后进入基点拾取。
5. 基点拾取：提示「请指定基点」，复用 CAXA 原生对象捕捉（端点、中点、交点、圆心等）。
6. 事务规范：所有图元修改应包裹在 CRX 事务内，出错回滚，防止数据库损坏；操作完成后清除高亮、恢复正常选择状态。
7. 附加：同时支持本身就是单条多段线的轮廓（点选即整条链，跳过遍历）。
四、功能 1：链选移动（chainmove）
流程：拾取边 → 自动串链并高亮 → 右键确认 → 拾取基点 → 进入移动交互。
期望：拖动时整组轮廓实时跟随预览，支持正交锁定、输入距离、相对坐标，目标点同样有对象捕捉。
点目标点后：整套链同步移动，图元原位搬走（不保留原图），轮廓内部相对位置不变。
完成后不自动选中（与原生 MOVE 一致）；右键或 ESC 中途放弃则图纸不得有任何改动。
五、功能 2：链选复制（chaincopy）
流程同上，进入复制交互，支持多重复制：连续点多个放置点，每点一次生成一整套轮廓。
原图始终保留；副本是独立几何，连通关系与图元结构不变（不自动合并多段线）。
右键结束本次复制，ESC 随时终止；不做放置则视为无副本。
六、链选改层（cxchain）+ 模式 B
对话框：显示已选图元数与当前图层；目标图层可从列表选择或直接输入新名称；可勾选「图层不存在时自动创建」。
模式 A（现有行为）：只把图元移到目标图层，颜色、线型、线宽不动。
模式 B：改层同时把图元的颜色/线型/线宽改成随层（我按 ByLayer 实现：颜色 256、线型 ByLayer、线宽 -1），效果与目标图层一致；勾选框默认勾选并记住上次选择。
模式 B 只作用于 cxchain；chainmove / chaincopy 不带图层参数，不受影响。
七、UI 与命令约定
三个功能注册为一组菜单/工具条；提示文字、状态栏风格统一。
全局开关命令：cxcxtol（端点容差）、cxcxpreview（预览开关）、cxcxsel（拾取模式：逐条 ↔ 选择集框选）。
异常兜底文案：「未找到连通轮廓」「部分图元锁定，无法操作」等。
八、已实测确定的技术边界（需要你认可这个取舍）
CAXA 的 CRX SDK 没有导出 crxedDragGen、crxedGrDraw、crxedGrVecs、crxdbEntUpd，所以原生 MOVE/COPY 那种“任意多个图元一起跟随鼠标”的预览无法复刻。当前 v15 的落地是：

单连通轮廓：临时多段线预览，能跟随鼠标；
多条互不相连的轮廓：整组仍会一起移动/复制（结果正确），但拖动阶段回退成原生取点，没有跟随预览；
任何预览失败都自动回退取点，命令必须能走完，绝不卡死。
九、请确认两点
1. 模式 B 的“随层”就按 ByLayer 做（以后改图层，图元跟着变）——对吗？还是要“把图层当下的具体颜色/线型/线宽值抄给图元”（抄死、不跟随）？
2. 第八节的预览取舍，接受“单连通有预览、多连通无跟随预览但结果正确”这一现状吗？还是要求必须做到多连通也跟随（那需要换实现路线，我会先说明代价再动手）？

## 0. 现状一句话

CAXA CAD 电子图板 **2024 x64** 的 CRX 插件（**最终版 = v22**）：
点一条边 → 立即串链染红 → 可继续点选并集 → 右键确认 → 基点（带单连通预览）→
整组移动 / 多点复制 / 弹窗改图层（模式 B = 整对象拷贝目标图层颜色/线型/线宽）。
服务于 dxf2cnc 前处理。

产物：`CxChainLayer\bin\x64\Release\CxChainLayer_v22.crx`（101,888 B）。

配套文档：本目录 `caxa插件开发需求.md`（原始需求全文）·
`CxChainLayer\README.md`（使用/编译/加载/排障）·
SDK 官方文档与示例地图见 §1.5。

---

## 1. 机器与环境（全部实测）

| 项 | 值 |
|---|---|
| 系统 | Windows 10 专业版 build 19045 |
| CAXA | `D:\Program Files\CAXA`（注册名「CAXA CAD 电子图板 2024 (x64)」），主程序 `Bin64\CDRAFT_M.exe` |
| CRX SDK | `D:\Program Files\CAXA\CRX`（`Inc` / `Lib` / `Doc` / `ObjectCRX_Samples`） |
| 导入库（7 个） | `Crx.lib CrxDb.lib CrxEdApi.lib CrxGe.lib CrxGi.lib CrxSpt.lib CrxUi.lib` |
| 编译环境 | **VS2022 Build Tools**，`D:\BuildTools`（无 IDE） |
| MSVC | 14.44.35207（工具集 v143），MFC v140 动态链接 |
| MSBuild | `D:\BuildTools\MSBuild\Current\Bin\MSBuild.exe` |
| dumpbin | `D:\BuildTools\VC\Tools\MSVC\14.44.35207\bin\Hostx64\x64\dumpbin.exe` |

编译命令（保持 TargetName 递增避免文件锁）：

```bat
D:\BuildTools\MSBuild\Current\Bin\MSBuild.exe CxChainLayer.vcxproj ^
  /p:Configuration=Release /p:Platform=x64 /p:TargetName=CxChainLayer_vNN
```

⚠️ 重新加载前必须卸载旧版（模块管理器取消勾选 + 重启图板最稳），否则 LNK1104/加载冲突。
同会话内同名应用第二次 `LoadModule` 会报 0x80070057（参数错误），再勾选一次即可成功，日志可判别版本。

日志：`%TEMP%\cxchain_trace.log`（关键行见 §6）。

日志：`%TEMP%\cxchain_trace.log`（关键行见 §6）。
打开方式：双击 `CxChainLayer.sln`（VS/BuildTools）或 VS Code 任务（`.vscode\tasks.json` 调 `build.bat`）。

---

## 1.5 SDK 文档 · 示例 · 头文件地图（新会话先看这里）

### 官方文档（CHM，已核验存在）

| 文件 | 内容 |
|---|---|
| `D:\Program Files\CAXA\CRX\Doc\ObjectCRX_Main.chm` | 编程指南（架构、命令注册、jig、事务等主题） |
| `D:\Program Files\CAXA\CRX\Doc\ObjectCRX_Ref.chm` | 接口参考（类/函数逐条说明） |

注意：**CHM 里的接口声明≠已导出**，写代码前先查 §6.1/6.2 对照表或用 dumpbin 验证。

### 官方示例（ObjectCRX_Samples\，12 章）

| 目录 | 本项目用到的点 |
|---|---|
| `Chapter09_UserObjects\CircleJig` | **CRxEdJig 唯一参考**（sampler/update/entity 三件套、doIt 用法） |
| `Chapter01_HelloWorld\Hello1` | 入口点/注册模板（IMPLEMENT_ARX_ENTRYPOINT） |
| `Chapter02_BasicObjects\GetEntsOnLayer` | 遍历模型空间、实体筛选 |
| 其余 Chapter03~12 | 块/符号表/UI/反应器等，需要时再查 |

### 关键头文件地图（Inc\，本项目的接口都在这几个里）

| 头文件 | 管什么 | 本项目用到的类/函数 |
|---|---|---|
| `dbjig.h` | CRxEdJig 动态拖动 | sampler/update/entity/acquirePoint |
| `dbcolor.h` | 颜色模型 | CRxCmColor/CRxCmEntityColor/方式字节（§4.1 红线） |
| `dbsymtb.h` | 符号表记录 | 图层记录 color/linetypeObjectId/lineWeight |
| `dbmain.h` | 实体/数据库基类 | CRxDbEntity::setColorIndex/setColor/setLayer/setLinetype |
| `crxedcds.h` | 交互函数 | crxedGetPoint/EntSel/SSGet/Redraw/UpdateDisplay |
| `cdscodes.h` | 返回码 | RTNORM/RTCAN/RTKWORD、crx_point |

### 接口可用性验证命令（写代码前先跑）

```bat
:: 查 DLL 导出表（运行时真有没有）
D:\BuildTools\VC\Tools\MSVC\14.44.35207\bin\Hostx64\x64\dumpbin.exe /exports "D:\Program Files\CAXA\CRX\Bin64\CrxEdApi.dll"

:: 查导入库符号（链接时能不能链上；只搜函数名）
dumpbin /linkermember:1 "D:\Program Files\CAXA\CRX\Lib\CrxDb.lib"
```

对照：头文件里声明的接口**不一定导出**（实测未导出清单见 §6.2）；
导出的接口**行为也可能不符预期**（§6.3）。

---

## 2. 命令清单（最终版）

| 命令 | 全局名 | 作用 |
|---|---|---|
| `cxchain` | `CXCXCHAIN` | 链选 → 右键确认 → 对话框改图层（模式 A/B） |
| `chainmove` | `CXCXMOVE` | 链选 → 基点 → 目标点，整组移动 |
| `chaincopy` | `CXCXCOPY` | 链选 → 基点 → 多放置点，整组复制（原图保留） |
| `cxcxtol` | `CXCXTOL` | 端点容差（默认 0.01） |
| `cxcxpreview` | `CXCXPREVIEW` | 预览开关（默认开） |
| `cxcxsel` | `CXCXSEL` | 拾取模式：逐条（默认，v4 交互）↔ 选择集框选 |

全局变量：`g_CxCxTol` / `g_bShowPreview=true` / `g_bUseSSGet=false`（v22 默认逐条）。

---

## 3. 交互流程（最终定版）

```
拾取轮廓边（点一条立即串链+染红，可继续点并集）
  → 右键/回车确认（rc=5000 且已选非空）
  → [cxchain] 弹图层对话框（模式 B 默认勾选，记住会话选择）
  → [move/copy] crxedGetPoint 基点（原生捕捉）
  → 单连通轮廓：临时多段线 jig 预览跟随；多连通：回退 GetPoint
  → 落变换：move 搬原图元；copy 先还原颜色再 clone（防红色残留）
```

- 串链算法：端点容差网格索引（`ChainEngine`，纯 C++ 可单测）。
- 过滤：文字/标注/填充/块内图元不参与。
- 校验：拾取失败/空选择打印退出；锁定/冻结弹窗退出。
  **开放链/自相交不再弹窗**（用户要求撤掉）。
- ESC 限制：`crxedEntSel` 把右键映射成 RTCAN（与 ESC 同值），
  已选图元后按 ESC 会被当成确认——SDK 语义限制，无解，用户已知悉。

---

## 4. 模式 B 定版语义（v22，重要）

**用户需求原话**："让选好的线串，使用目标图层的参数，真正完全的融入目标图层。"

**v22 实现 = 整对象拷贝（快照）**：

```cpp
// ApplyStyleFromLayer(pEnt, pszLayer)：按名 getAt 打开图层记录（不迭代层表）
const CRxCmColor layColor = pRec->color();   // 图层颜色对象整体拷贝
pEnt->setColor(layColor);
pEnt->setLinetype(pRec->linetypeObjectId()); // 图层线型 ID
pEnt->setLineWeight(pRec->lineWeight());     // 图层线宽值
```

- 改层瞬间显示 = 目标图层的颜色/线型/线宽 ✓
- 之后改图层颜色，图元**不跟随**（存的是具体值）；需要再跑一次 cxchain。
- 属性面板显示具体色号，不是"随层"。

### 4.1 为什么不能"随层"（血泪史，别再试）

| 写法 | 结果 |
|---|---|
| `setColorIndex(256)` | **渲染成黑色**（v18/v19/v20 三次实证） |
| `setColorIndex(0)`（随块） | 渲染成黑色 |
| `setColor(CRxCmColor+setColorMethod(kByLayer))` | 读回异常值，显示黑/深色（v20 实证） |
| 抄图层色号 `pRec->color().colorIndex()` → setColorIndex | 部分图层返回 0 → 黑（v17 实证） |
| **拷贝图层颜色对象 `setColor(pRec->color())`** | **✓ 唯一安全（v22 定版）** |

原理：随层标记在 CRxCmEntityColor 的方式字节（0xC0），不在 ACI 数字里；
`colorIndex()` 把随层读成异常值，`setColorIndex` 只写 ACI 数，方式字节不受控。
"染红→还原"的临时染色只能用显式色 1..255（1=红，v6 起稳定）。

---

## 5. 源码结构（最终版，全部现行）

```
CxChainLayer\
├── ChainEngine.h/.cpp   端点连通链搜索引擎（纯 C++，网格索引 + PathOrder 双向走链）
├── ChainPick.h/.cpp     采集快照 + 逐条/ssget 拾取 + 串链 + 染红/还原 + 锁定检查
│                        （IsLayerLockedOrFrozen 按名 getAt，在匿名 ns 外）
├── ChainJig.h/.cpp      预览：单连通临时 CRxDbPolyline（弧 24 段采样 + 接缝校验）
├── TransformCmd.cpp     chainmove / chaincopy（AcquirePoint 预览回退逻辑）
├── ChainCmd.cpp         cxchain（对话框 + ApplyLayer + ApplyStyleFromLayer）
├── LayerDialog.h/.cpp   改层对话框（IDC_CHECK_BYLAYER 默认 TRUE，s_bLastStyleByLayer）
├── LayerUtil.h/.cpp     图层名收集/存在性/Ensure/LayerOf
├── CrxEntryPoint.cpp    入口 + 命令注册 + 工具条/Ribbon
├── CxTrace.h/.cpp       日志（%TEMP%\cxchain_trace.log）
├── StdAfx.h/.cpp        预编译头
├── CxChainLayer.vcxproj/.filters/.sln / resource.h / CxChainLayer.rc
├── build.bat / .vscode\tasks.json
└── README.md            使用说明
```

### 关键实现要点（改代码前必读）

1. **jig.entity() 必须返回非 NULL**（NULL → drag() 死循环，v7 卡死教训）。
2. **预览实体不入库**：`new CRxDbPolyline()` 裸对象 transformBy，jig 每帧自己画；
   入库对象（块参照/克隆）拖动期间**不重绘**（v9–v14 全部失败的原因）。
3. **块参照预览不可行**：未入库块参照 database()=NULL 解析不到块定义；入库不重绘。
4. **PathOrder 已改双向走链**：种子在链中间也能覆盖全链（v18）。
5. **预览接缝校验**：拼点后距尾部 > 1.5×tol 即放弃预览（宁可不画，不画假斜线）。
6. **并集防重复染色**：marked 里已有的 id 跳过（否则还原残留红色）。
7. **克隆前必须 Unmark**（copy 分支），否则副本继承红色。
8. **不迭代层表/块表**（2024 上会崩）；用 `getAt(名字)` 单条打开。

---

## 6. SDK 导出实况（2024 版，写代码前先查这张表）

### 6.1 可用（已导出，实测）

- `crxedGetPoint / crxedGetKword / crxedInitGet / crxedEntSel / crxedSSGet / crxedSSFree / crxedSSName / crxedSSLength / crxedRedraw / crxedUpdateDisplay / crxedCommand / crxedGetString / crxedGetStringB`
- `crxdbGetObjectId / crxdbGetAdsName / crxdbOpenObject / crxdbEntDel`
- `CRxDbEntity::setColorIndex / setColor(CRxCmColor) / colorIndex / setLayer / setLinetype(名字或ID) / setLineWeight / transformBy / clone / close`
- `CRxDbLayerTableRecord::color / setColor / linetypeObjectId / lineWeight / isLocked / isFrozen / entityColor`
- `CRxDbDatabase::byLayerLinetype / continuousLinetype`
- `CRxDbBlockTableRecord::appendAcDbEntity / getAt(名字)`

### 6.2 只有声明、未导出（LNK2001，别用）

- `CRxDbEntity::entityColor()`（v17 实证）
- `CRxCmEntityColor::colorIndex()`（v17 实证）
- `crxedSSSetFirst / crxedGrDraw / crxedGrVecs / crxedDragGen`（v13/v14 实证，CrxEdApi.lib 全 77 符号核对）
- `CRxDbEntity::highlight()/unhighlight()`（头文件被注释）
- `crxdbTransactionManager`（返回 NULL，本版无事务）

### 6.3 行为坑（编译能过但结果错）

- `setColorIndex(256)` 渲染成黑（§4.1）
- `colorIndex()` 读随层返回异常值（0 或方式字节泄漏），不是 256
- `crxedEntSel` 右键 = RTCAN
- jig 拖动期间入库对象不重绘；`crxedUpdateDisplay()` 在 update() 里调用有重入风险（需防重入标志）

---

## 7. 预览方案演进史（一句话教训）

| 版本 | 方案 | 结局 |
|---|---|---|
| v2–v6 | 临时多段线（未入库）jig | ✓ 单连通可用（v6 定版交互） |
| v7 | entity() 返回 NULL | 卡死 |
| v8 | 回 v6 | ✓ |
| v9–v12 | 块参照（入库/未入库都试了） | 不重绘 / 解析不到块定义，全部失败 |
| v13–v14 | ghost 克隆 + Redraw/UpdateDisplay | 残影/闪烁/整屏重画开销，弃 |
| v15–v16 | v6 交互 + 模式 B | 基线 |
| v17 | 模式 B 抄色号 | 黑 |
| v18–v19 | PathOrder 双向 + 接缝校验 + 还原净化 | 预览修好，模式 B 仍黑 |
| v20–v21 | 随层对象写 / 占位值判断 | 仍黑（随层写路径全坏） |
| **v22** | **v6 交互 + 模式 B 整对象拷贝** | **✓ 定版** |

---

## 8. 已知边界（用户已接受）

- 多连通（多条互不相连轮廓）无跟随预览，回退 GetPoint，结果正确。
- 分叉链（对角线在角点相连）预览自动关闭（接缝校验），移动/复制结果完整。
- 模式 B 是快照不是随层（§4）。
- 无事务管理器：大批量操作前建议存盘；命令内失败路径会尽量还原。
- 临时染色只能用显式色；选中反馈=红(1)。
- 开放链/自相交不弹窗（用户要求）。

---

## 9. 加新功能的步骤（照 v22 模板）

0. 先读：本文 §1（环境）→ §1.5（文档地图）→ §5（结构）→ §6（接口可用性）。

1. `CrxEntryPoint.cpp`：命令入口函数声明 + `addCommand`（照 CXCXMOVE 抄）。
2. 新 cpp：`PickChainInteractive` → 业务逻辑 → `UnmarkChain` 收尾（所有退出路径）。
3. 改图元颜色**只用显式色 1..255**（§4.1 红线）。
4. 弹 MFC 对话框记得 `CCrxModuleResourceOverride`。
5. TargetName 递增编译，dumpbin 验 `crxrxEntryPoint`，卸旧再加载。
6. 出问题先看 `%TEMP%\cxchain_trace.log`，再查 §6 导出表。

---

## 10. 变更记录（简）

- 12-21：v2–v6 逐条串链交互定型；染色还原机制。
- 12-22 上午：v7 卡死（entity=NULL）→ v8 修复。
- 12-22 午：v9–v14 块参照/ghost 预览全部失败（导出表缺 GrDraw/DragGen）。
- 12-22 午：v15 回退 v6 交互；Final 补弹窗校验 → 用户否决"确认后才串链"。
- 12-22 下午：v17 模式 B 抄色号 → 黑；v18 PathOrder 双向 + 接缝校验；v19 净化（无效）。
- 12-22 傍晚：v20/v21 随层对象写仍黑 → **随层写路径全坏定论**。
- **12-22：v22 定版**——v6 交互 + 模式 B 整对象拷贝；清理工程，保留 v22 产物。
