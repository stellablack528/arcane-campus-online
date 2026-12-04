# Arcane Campus Online

一款可单人游玩、也可与朋友小范围联机的魔法校园文字 RPG。玩家从对角巷入学，在校园里学会咒语、探索、和会记得上次交谈的 NPC 相遇。项目同时用这些真实玩法练习 C++ 网络编程与数据库事务。

A magical-campus text RPG for solo play and small trusted multiplayer groups. The project uses real gameplay to demonstrate C++ networking and transactional persistence.

## 快速试玩 / Quick start

使用支持 C++20 的编译器、CMake 3.20+、Qt 6（Core、Widgets、Network、Sql 与 SQLite 驱动）。也可以在 Qt Creator 打开根目录 `CMakeLists.txt`，选择桌面 Qt Kit，构建并运行 `HogwartsOnline`。

```sh
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

首次运行选择「创建新生角色」。默认自动创建本地 `campus.sqlite`，不需要 MySQL 或 AI Key。选好魔杖偏好后从对角巷开始，亲自领魔杖、买齐用品，再乘车、分院、上第一堂魔咒课。用登记时的**用户名和学院**继续角色。[本地试玩指南](docs/PLAY_LOCAL_QT_CREATOR.md)

### 同机双人演示 / Two-player demo

1. 启动同一构建下的 `ArcaneCampusLiveServer`（Windows 为 `.exe`）。默认监听 `127.0.0.1:8888`。
2. 打开两个客户端，用两个不同昵称、**相同时代**的学生完成第一堂魔咒课，再一起去大礼堂。
3. 在「地点」频道发言。让其中一位去图书馆，验证不再收到礼堂发言；再用 `/owl 昵称 内容` 验证跨场景送信。

这是本机或可信局域网试玩，不是面向公网的服务。客户端与服务端请使用同版本；目前联机共享聊天和在场信息，不共享剧情存档。局域网配置与协议见[联机说明](src/network/README.md)。

## 当前可玩内容 / Playable today

- **新生序章：** 创建学生、定制魔杖、对角巷采购、入学旅程、四学院分院、练习并掌握漂浮咒。
- **校园生活：** 上课、用餐、休息、探索和禁林风险；首周「铜鸟失控」会根据魔咒水平、缺课和玩家选择留下不同后果。第 3～5 周目前以日程为主，不算完整剧情。[学期玩法](docs/FIRST_TERM_WEEKS_1_5.md)
- **能力与人物：** 随身册查看档案、魔杖、咒语和重要经历；在图书馆用漂浮咒或请同学帮忙接住借阅册。三个时代已有双语 NPC 卡和交谈记忆；可导入原创角色包。[NPC 角色包](docs/reports/OPEN_WORLD_NPC_TASK_REPORT.md)

## 实际架构 / Current architecture

```mermaid
flowchart LR
    UI[Qt 6 Widgets] --> App[应用层入口]
    App --> Calendar[游戏与学期]
    App --> TaleState[TaleState 剧情运行时]
    World[世界包] --> TaleState
    Calendar -->|日程与课堂结果| TaleState
    App --> SQLite[(本地 SQLite 存档)]
    App --> Client[网络会话]
    Client <-->|Qt TCP 与换行分隔的 JSON| Server[独立校园联机服务]
```

| 层 | 现在使用的技术与边界 |
|---|---|
| 游戏与学期 | `ArcaneSchoolCalendar` 负责课表、健康、出勤和学期推进。主线为从入学到毕业，当前可玩范围是第一学期第 1～5 周。第一堂魔咒课只解锁自由探索 |
| 世界包 | `ArcaneWorldPack` 加载现有三个时代，提供地点、事件版本、双语人物绑定和证据文本 |
| 剧情 | `ArcaneTaleStateRuntime` 根据日程和角色状态筛选可用事件，应用条件与效果。所选案件版本和玩家决定随档保存 |
| 网络 | `ArcaneCampusWire` 提供 Qt TCP、开房、场景聊天、在线猫头鹰与重连。按世界 ID 和公共场景 ID 分房，单人章节期间离房。`ArcaneCampusLiveServer` 可独立运行 |
| 数据库 | 默认 SQLite 自动存档，DAO 与 RAII 事务；MySQL 是可选的 Windows 开发路径，非 Linux 部署依赖 |
| Linux 原生实验 | [`src/server`](src/server/TESTING.md) 可单独构建。POSIX 非阻塞 socket 原型目前以接收连接为主，尚未接管游戏联机 |
| 构建与验证 | CMake、CTest；Qt 回环联机、章节回归、真实 SQLite 保存恢复与故障注入 |

**`epoll`、共享协作事件和 Linux 压测尚未交付。** Redis、线程池与公网部署不是 v1 前置条件。

## 工程验证 / Engineering evidence

```sh
ctest --test-dir build -C Debug -R 'ArcanePlayableBaselineTest|ArcaneCampusWireTest|ArcaneCampusLocalSaveTest|ArcaneOpenWorldNpcTest|ArcaneCharacterProfileWidgetTest' --output-on-failure
```

- `ArcaneCampusWireTest`：通过真实 TCP 回环连接验证时代／场景隔离、跨场景送信、消息边界和重连。
- `ArcanePlayableBaselineTest`：从新档跑过入学、三种课堂经历、第二周查案和两种结局，在独立进程中核实已保存的事件版本、证据、地点和角色状态。
- `ArcaneCampusLocalSaveTest`：使用临时 SQLite 文件验证剧情购买、故障注入回滚、角色能力和借阅册结果恢复。
- `ArcaneOpenWorldNpcTest` 和 `ArcaneCharacterProfileWidgetTest`：验证人物包校验、交流记忆、自定义角色和档案展示。

## 版本方向 / Roadmap

目标是一段从入学到第二周结算、能独玩也能邀请朋友玩的完整校园短篇。多人先只共享一件协作事件，个人剧情和背包仍以自己的本地存档为准。工程上用同一套协议测试验证 Qt 与未来的原生 Linux 服务，数据与 Linux 性能结论以可复现实验为准。[阶段任务与验收标准](docs/FIRST_TERM_WEEKS_1_5.md#v1-试玩范围与后端交付顺序)

长期目标是让创作者提供世界观、规则与人物设定，产出可验证、可运行的 RPG 内容包。先用魔法校园把格式和规则跑通，再扩展生成工具。[内容包说明](docs/CONTENT_PACKS.md)

本项目是非商业同人作品。Harry Potter 相关原著与角色权利归其权利人所有。
