#ifndef ROUTE_TABLE_H
#define ROUTE_TABLE_H

#include <Arduino.h>
#include <WebServer.h>

// API 路由描述的唯一真源（数组实例 kRoutes[] 定义在 ServerManager.cpp）。
//
// 以前路由分散在 addApiHandlers() 的几十行 server.on(...) 里，而
// docs/API.md §2「端点总览」是另一份手工维护的清单，两边靠约定同步，
// 历史上多次出现漏改 / 吞行。现在：
//   - 固件注册：addApiHandlers() 遍历 kRoutes[]，鉴权由 auth 字段统一包装
//   - 文档生成：tools/gen_api_routes.py 解析 kRoutes[] 生成 §2 表格
//   - 一致性校验：脚本 --check 模式比对源码与文档，可接入 CI
// 增删路由只改 kRoutes[] 一处。
//
// handler 用普通函数指针而不是 WebServer::THandlerFunction（std::function）：
// 后者每个 32 字节，35 条 × 2 个字段会白占约 2KB RAM。所有 handler 都是
// 自由函数，注册时再隐式转成 std::function 即可。
using RouteHandler = void (*)();

struct RouteDef
{
    HTTPMethod method;          // HTTP_GET / POST / PUT / PATCH / DELETE
    const char *path;           // 含 {} 占位符的一并交给 UriBraces
    RouteHandler handler;       // 主 handler
    RouteHandler uploadHandler; // 上传回调；nullptr = 无
    bool auth;                  // true = 注册时统一包 requireAuth
    const char *summary;        // 写入 docs/API.md 的用途列
};

#endif
