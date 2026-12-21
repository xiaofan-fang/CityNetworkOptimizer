#include "sample_data.h"
/* 课程设计示例数据：城市相对位置仅用于网络图绘制，不是测绘经纬度；成本单位为万元。 */
const SampleCity SAMPLE_CONNECTED_CITIES[] = {
    {"JNI", "济南", 265.0, 270.0, "鲁中通信枢纽，承担省会方向干线汇聚。"},
    {"ZBO", "淄博", 415.0, 235.0, "连接济南与胶东方向的工业城市节点。"},
    {"WFA", "潍坊", 585.0, 245.0, "胶东半岛西侧的区域转接中心。"},
    {"QDA", "青岛", 793.0, 278.0, "沿海核心节点，连接胶东与鲁南方向。"},
    {"YTA", "烟台", 795.0, 128.0, "胶东半岛北部通信节点。"},
    {"WHA", "威海", 912.0, 150.0, "半岛东端节点，经烟台接入骨干网。"},
    {"RZI", "日照", 670.0, 432.0, "鲁南沿海节点，连接临沂与青岛方向。"},
    {"LYI", "临沂", 520.0, 452.0, "鲁南区域汇聚节点。"},
    {"ZZA", "枣庄", 380.0, 515.0, "鲁南南部节点，接入临沂和济宁。"},
    {"JNG", "济宁", 263.0, 462.0, "鲁西南方向通信节点。"},
    {"TAN", "泰安", 235.0, 355.0, "济南以南的干线节点。"},
    {"DYI", "东营", 520.0, 90.0, "黄河三角洲区域节点。"}
};
const size_t SAMPLE_CONNECTED_CITY_COUNT = sizeof(SAMPLE_CONNECTED_CITIES) / sizeof(SAMPLE_CONNECTED_CITIES[0]);
const SampleRoad SAMPLE_CONNECTED_ROADS[] = {
    {"JNI", "ZBO", 18.00, "济淄干线"},
    {"JNI", "WFA", 64.00, "东西向备用路由"},
    {"JNI", "TAN", 24.00, "济泰干线"},
    {"JNI", "JNG", 46.00, "鲁西南干线"},
    {"JNI", "DYI", 31.00, "济东干线"},
    {"ZBO", "WFA", 27.00, "淄潍干线"},
    {"ZBO", "DYI", 33.00, "淄东迂回路由"},
    {"ZBO", "TAN", 39.00, "鲁中联络线"},
    {"ZBO", "LYI", 62.00, "鲁中—鲁南备用路由"},
    {"WFA", "QDA", 35.00, "潍青干线"},
    {"WFA", "YTA", 44.00, "胶东半岛联络线"},
    {"WFA", "RZI", 58.00, "潍日备用路由"},
    {"WFA", "DYI", 41.00, "黄河三角洲联络线"},
    {"WFA", "LYI", 72.00, "鲁中—鲁南长距路由"},
    {"QDA", "YTA", 38.00, "青烟干线"},
    {"QDA", "RZI", 51.00, "青日沿海干线"},
    {"QDA", "WHA", 65.00, "半岛东端备用路由"},
    {"YTA", "WHA", 22.00, "烟威干线"},
    {"YTA", "DYI", 69.00, "跨海河备用路由"},
    {"RZI", "LYI", 29.00, "日临干线"},
    {"LYI", "ZZA", 34.00, "临枣干线"},
    {"LYI", "JNG", 55.00, "沂蒙—鲁西南联络线"},
    {"LYI", "TAN", 67.00, "鲁南—鲁中备用路由"},
    {"ZZA", "JNG", 41.00, "枣济联络线"},
    {"JNG", "TAN", 37.00, "济泰西南联络线"}
};
const size_t SAMPLE_CONNECTED_ROAD_COUNT = sizeof(SAMPLE_CONNECTED_ROADS) / sizeof(SAMPLE_CONNECTED_ROADS[0]);

const SampleCity SAMPLE_DISCONNECTED_CITIES[] = {
    {"JNI", "济南", 265.0, 270.0, "第一连通分量：鲁中胶东组。"},
    {"ZBO", "淄博", 415.0, 235.0, "第一连通分量节点。"},
    {"WFA", "潍坊", 585.0, 245.0, "第一连通分量节点。"},
    {"QDA", "青岛", 793.0, 278.0, "第一连通分量节点。"},
    {"YTA", "烟台", 795.0, 128.0, "第一连通分量节点。"},
    {"WHA", "威海", 912.0, 150.0, "第一连通分量节点。"},
    {"JNG", "济宁", 263.0, 480.0, "第二连通分量：鲁南组。"},
    {"LYI", "临沂", 520.0, 462.0, "第二连通分量节点。"},
    {"ZZA", "枣庄", 400.0, 540.0, "第二连通分量节点。"},
    {"RZI", "日照", 690.0, 492.0, "第二连通分量节点。"}
};
const size_t SAMPLE_DISCONNECTED_CITY_COUNT = sizeof(SAMPLE_DISCONNECTED_CITIES) / sizeof(SAMPLE_DISCONNECTED_CITIES[0]);
const SampleRoad SAMPLE_DISCONNECTED_ROADS[] = {
    {"JNI", "ZBO", 18.00, "第一分量干线"},
    {"JNI", "WFA", 64.00, "第一分量备用路由"},
    {"ZBO", "WFA", 27.00, "第一分量联络线"},
    {"WFA", "QDA", 35.00, "第一分量干线"},
    {"WFA", "YTA", 44.00, "第一分量联络线"},
    {"QDA", "YTA", 38.00, "第一分量干线"},
    {"YTA", "WHA", 22.00, "第一分量干线"},
    {"QDA", "WHA", 65.00, "第一分量备用路由"},
    {"JNG", "ZZA", 41.00, "第二分量干线"},
    {"ZZA", "LYI", 34.00, "第二分量干线"},
    {"LYI", "RZI", 29.00, "第二分量干线"},
    {"JNG", "LYI", 55.00, "第二分量联络线"}
};
const size_t SAMPLE_DISCONNECTED_ROAD_COUNT = sizeof(SAMPLE_DISCONNECTED_ROADS) / sizeof(SAMPLE_DISCONNECTED_ROADS[0]);