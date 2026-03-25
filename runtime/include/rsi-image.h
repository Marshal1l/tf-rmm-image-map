#include <rsi-walk.h>
#include <smc.h>
#include <spinlock.h>

#define SHIFT 12
#define A_PAGE_SIZE (1UL << SHIFT)

#define MAX_URL_SIZE (1024UL)

#define IMAGE_ID_LEN 1024

#define ALIGN(x) ((x) & ~(A_PAGE_SIZE - 1))

#define LOWER_12_BITS(x) ((x) & 0xFFF)
