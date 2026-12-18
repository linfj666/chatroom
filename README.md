# 实验4 多线程多用户聊天室（Qt 6）

东莞理工学院 计算机科学与技术学院 · Qt 应用程序开发
林福佳 2024414300110 24软卓一班

## 目录结构

```
chatroom/
├── chatroom.pro          # subdirs 工程：server + client
├── common/
│   └── protocol.h        # 一行一个 JSON 的协议（登录/消息/私聊/退出/用户列表）
├── server/
│   ├── server.pro
│   ├── main.cpp
│   ├── serverwindow.h/.cpp/.ui   # 服务器界面：端口、启动/停止、状态、日志
│   ├── chatserver.h/.cpp         # QTcpServer/QTcpSocket、用户列表、广播/私聊
│   ├── messageworker.h/.cpp      # QObject + moveToThread，JSON 编码线程
│   └── logthread.h/.cpp          # 继承 QThread，异步写日志文件
└── client/
    ├── client.pro
    ├── main.cpp
    └── clientwindow.h/.cpp/.ui   # 登录页 + 聊天页、消息收发、用户列表
```

## 运行方法

在 Qt Creator 打开 `chatroom.pro`（Kit 选 Qt 6.x MinGW 64-bit）：

1. 构建整个 subdirs 工程；
2. 运行 **server**（子工程 server），点“启动服务器”（默认端口 5555）；
3. 运行 **client**，填写昵称登录；想开第二个客户端，可在工程目录直接再启动一次
   `client.exe`（或把 client 的构建产物复制一份再运行）；
4. 勾选“私聊”并选中右侧用户，可以向该用户私发消息。

## 协议（JSON，每行一条）

| 方向 | type | 字段 | 说明 |
|---|---|---|---|
| C→S | login | username | 登录，昵称不能为空、不能重复 |
| C→S | message | text, to(可选) | 不带 to 为广播；带 to 为私聊 |
| C→S | logout | username | 主动退出 |
| S→C | login_ok | username | 登录成功 |
| S→C | error | text | 错误提示 |
| S→C | message | sender, text | 广播消息 |
| S→C | private | sender, to, text | 私聊消息（目标和发送者各收一份） |
| S→C | newuser | username | 新用户加入 |
| S→C | leave | username | 用户离开 |
| S→C | userlist | userlist[] | 当前在线用户列表（排序） |

## 线程模型

| 线程/机制 | 承担的任务 | 跨线程通信 |
|---|---|---|
| 主线程 | QTcpServer/QTcpSocket 的全部读写、界面刷新 | 通过队列信号与工作线程交互 |
| QThreadPool + QRunnable（`ParseTask`） | 并行解析客户端发来的 JSON | `QMetaObject::invokeMethod(..., Qt::QueuedConnection)` 投递回主线程；按序号 `nextSeq` 还原同一客户端顺序 |
| QThread 子类（`LogThread`） | 把日志异步写入 `logs/server_日期.log` | 互斥锁 + 等待条件的线程安全队列；`logWritten` 信号 |
| QObject + moveToThread（`MessageWorker`） | 把 QJsonObject 编码成一行 JSON 字节 | `requestEncode` / `encoded` 排队信号（QueuedConnection） |

> 关键原则：**QTcpSocket 只在它所属的线程（主线程）里使用**。线程池和编码线程只处理数据，
> 不直接碰 Socket；所有发送都回到主线程执行 `socket->write()`。

## 测试

`测试结果.txt` 是自动化测试（同一份 ChatServer 源码 + QTcpSocket 模拟 3 个客户端）的输出：
32 项断言全部通过，覆盖 3 客户端同时在线的用户列表一致、广播不重不漏、私聊、重名拒绝、
连续快速发 20 条消息的顺序、客户端异常断开、离线私聊报错、服务器停止/重启重连、日志文件生成。
测试源码在 `tests/`（单独用 Qt Creator 打开 `tests/test.pro` 即可编译运行）。
`tests/gui/` 是界面联调测试（真实 ClientWindow + ChatServer，offscreen 运行），12 项断言全部通过：
登录切换页面、用户列表、广播/私聊显示、主动退出、服务器停止后的断线提示与按钮恢复。

## 可执行文件

`bin/server/server.exe` 与 `bin/client/client.exe` 已用 windeployqt 部署 Qt 运行库，
可以直接双击运行（不依赖 Qt Creator），方便同时开 3 个客户端截图/录视频。

## 截图材料

`code_txt/` 下 15 个 txt 是报告“代码截图”对应的源码片段，
文件名与报告里的【代码截图 N】一一对应。

`screenshots/code/` 是从 Qt Creator 中截取的核心代码截图（29 张），
`screenshots/run/` 是服务器与客户端真实运行、终端测试输出的截图。
