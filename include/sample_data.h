#ifndef CW_SAMPLE_DATA_H
#define CW_SAMPLE_DATA_H
#include <stddef.h>
typedef struct { const char *code; const char *name; double x; double y; const char *description; } SampleCity;
typedef struct { const char *a_code; const char *b_code; double cost; const char *note; } SampleRoad;
extern const SampleCity SAMPLE_CONNECTED_CITIES[];
extern const SampleRoad SAMPLE_CONNECTED_ROADS[];
extern const size_t SAMPLE_CONNECTED_CITY_COUNT;
extern const size_t SAMPLE_CONNECTED_ROAD_COUNT;
extern const SampleCity SAMPLE_DISCONNECTED_CITIES[];
extern const SampleRoad SAMPLE_DISCONNECTED_ROADS[];
extern const size_t SAMPLE_DISCONNECTED_CITY_COUNT;
extern const size_t SAMPLE_DISCONNECTED_ROAD_COUNT;
#endif