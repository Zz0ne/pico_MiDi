#include "zephyr/kernel.h"
#include "zephyr/sleep.h"

int main(void)
{
    while (1)
    {
        k_sleep(K_SECONDS(1));
    }

    return 0;
}
