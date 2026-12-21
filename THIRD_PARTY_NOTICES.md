# THIRD-PARTY NOTICES

本项目以 C17 编写，运行时/构建依赖第三方组件。以下列出与本仓库一起提供的第三方组件及许可说明。完整许可文本见 `LICENSE` 与 `third_party/mongoose/LICENSE`。

## Mongoose 7.20

- 项目：Mongoose — Embedded Web Server / Embedded Networking Library
- 版权：Copyright (c) 2004-2013 Sergey Lyubka; Copyright (c) 2013-2025 Cesanta Software Limited
- 来源：https://github.com/cesanta/mongoose/tree/7.20
- 仓库位置：`third_party/mongoose/`（mongoose.c、mongoose.h、LICENSE、COMMIT.txt、SOURCE.txt）
- 许可：GPLv2 或商业许可（双许可）；本项目按 GPLv2 使用，未经修改（以随附源码为准）。
- 说明：Mongoose 的 LICENSE 要求 GPL 使用者在再分发时提供 GPLv2 完整文本。本仓库根目录 `LICENSE` 提供 GNU General Public License version 2 全文。若需闭源/商业分发，请联系 Cesanta 取得商业许可。

## MySQL Connector/C 9.6

- 来源：本机 MySQL Community Server 9.6.0 安装目录的 Connector/C 头文件和库（libmysql.lib / libmysql.dll）。
- 许可：GPLv2 with Universal FOSS Exception（MySQL Connector/C 的官方许可）；本项目仅在本机课程设计环境动态链接使用，不把 MySQL 服务器/驱动源码纳入本仓库。
- 构建时需要的头文件和库由用户环境提供（`-DMYSQL_ROOT` / MYSQL_HOME）。生成的 build/ 目录中的 libmysql.dll、libssl-3-x64.dll、libcrypto-3-x64.dll 是 CMake 从本机 MySQL 安装目录复制的运行库；如需对外分发，请自行核对 MySQL 的许可与再分发要求。

## 封面校徽与报告模板

- `docs/assets/image1.jpeg`：青岛理工大学校徽，取自原始课程报告模板（`_reference/template_converted.docx`），仅用于本课程报告封面；未用于代码或商业用途。
- 报告模板、课程设计大纲及题目提示词的原件在工作目录上层，保持未修改。

## Python 生成/测试工具（非运行时依赖）

- Python 仅用于自动化测试、性能图与报告生成；性能图使用 matplotlib（Anaconda 环境，3.11.0）。不随服务运行，也不打包进可执行文件。
- 测试脚本仅使用 Python 标准库。

若需把本仓库作为公开或商业产品发布，请先完成上述许可审核；本课程设计交付仅用于课程学习与验收。
