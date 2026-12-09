# 房间猫咪列表 / RoomCatList

适用于 Mewgenics Windows x64，Steam Build 25143593；尚未适配 legacyv1_0（1.0.20941）。支持 English / 简体中文，首次使用默认英文。

## 功能

- 在家园侧栏打开猫咪列表，查看当前房间或全屋猫咪。
- 查看年龄、真实/遗传属性、职业、父母、突变和疾病；支持分组、多栏排序，悬停可看效果说明。
- 从列表调房、装箱，或将猫咪送至可接收的 NPC。
- 新生猫筛选和大猫数量控制：可调整规则，先复查方案，确认后才执行。
- 支持鼠标与手柄，可调整字号，记住窗口位置、语言和显示设置。

## Plan Cats

Open **House Tools** from the left sidebar. **Rooms** reads the furniture
effects and previews breeding pairs, arena and mutation candidates, and the
cats in each room. It checks five generations of available family records and
tries to separate close relatives who could breed. Set **Breeding focus** to
prioritize genetic stats or mutation slots. **Icon meanings** explains the
roles that **Add icons to unmarked cats** can add when you apply the plan.

**Adventure** lets you pick four classes or use **Auto**. It recommends
cats for each slot, shows their relevant stats and mutations, and offers alternatives when
enough adults are available. The selected option stages cats in the box and
reserves breeders. An adventure plan keeps cats already in the box. Assign the
suggested collars on the game's collar screen. If the roster is short, the
planner suggests waiting for kittens, breeding, or recruiting strays.

**Donations** shows spare adults, why they are suggested, and the NPCs who
currently accept each one. It reserves breeders, a team, high genetic stats,
and valuable mutation carriers. Select a cat's name to view its in-game
details. Select **Donate…** to choose and confirm a recipient. The dialog
starts with your **Preferred NPC** when eligible, and the suggestions refresh
after the donation finishes.

If House Planner is installed, the same panel includes a **Furniture** tab.
Use **LB/RB** to change tabs, the left stick and **A** to select, the right
stick to scroll, and **B** to go back.

## 安装

1. 安装 [Mewjector](https://github.com/githubuser508/mewjector)（API v3），并退出游戏。
2. 从 [Releases](https://github.com/ether-zhang/Mewgenics-RoomCatList/releases) 下载 ZIP，解压到 `Mewgenics/mods/`，确保路径为 `Mewgenics/mods/RoomCatList/RoomCatList.dll`。
3. 在游戏根目录 `chainloader.ini` 的 `[LoadOrder]` 下添加 `ModN=RoomCatList\RoomCatList.dll`，`N` 使用下一个连续编号。启动游戏即可。

## 编译

需要 Visual Studio 2022 C++ Build Tools、Windows SDK、Python 3（含 Pillow）和已安装的游戏。将仓库放在 `Mewgenics/mods/RoomCatList` 后运行：

```bat
git submodule update --init --recursive
build.cmd
```

产物位于 `build/`。退出游戏后运行 `apply-update.cmd`，安装编译出的 DLL、字体和侧栏资源，以及从本机游戏提取的猫咪立绘数据 `cat_art.bin`（缺少时猫咪卡片改用示意图）。

## 鸣谢

感谢 [Mewjector](https://github.com/githubuser508/mewjector)、[MewUI API](https://github.com/Pseudonym-Tim/mewgenics-ui-api) 和 [Dear ImGui](https://github.com/ocornut/imgui)。第三方许可证见 `licenses/`。原游戏资源归游戏权利人所有。
