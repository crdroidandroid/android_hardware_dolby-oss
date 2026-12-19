#pragma once
#include <stdio.h>
#define ALOGD(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#define ALOGE ALOGD
