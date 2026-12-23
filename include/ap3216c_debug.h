#ifndef AP3216C_DEBUG_H
#define AP3216C_DEBUG_H

#define AP3216C_DEBUG_OFF      0
#define AP3216C_DEBUG_RAW      1
#define AP3216C_DEBUG_COMPARE  2
#define AP3216C_DEBUG_FULL     3

/* Normal builds omit all diagnostic transactions and log calls. */
#ifndef AP3216C_DEBUG_MODE
#define AP3216C_DEBUG_MODE AP3216C_DEBUG_OFF
#endif

#endif
