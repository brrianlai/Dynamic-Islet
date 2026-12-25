// In front of the tests that don't have a CHECK of their own (sources_for in build/build.py).
int g_failures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { ++g_failures; std::printf("  FAILED %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)
