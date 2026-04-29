// CPPUTEST testing module

#include "CppUTest/TestHarness.h"
#include "core.h"

TEST_GROUP(FirstTestGroup)
{
};

TEST(FirstTestGroup, FirstTest)
{
    //noop
}

static i8 test(i8 val)
{
    if (val < 0) return -1;
    return val;
}

TEST(FirstTestGroup, SecondTest)
{
    int i = -16;
    for (; i < 0; i++)
    {
        CHECK_EQUAL(-1, test(i));
    }

    for (; i < 16; i++)
    {
        CHECK_EQUAL(i, test(i));
    }
}