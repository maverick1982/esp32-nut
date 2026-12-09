#ifndef NUT_VAR_ENTRY_H
#define NUT_VAR_ENTRY_H

#include <Arduino.h>

/**
 * One variable as a NUT client sees it (US-169): name and value of a LIST VAR line, and
 * number when GET TYPE gives no STRING flag for it. A copy: it outlives the data lock.
 */
struct NutVarEntry {
    String name;
    String value;
    bool number;
};

#endif  // NUT_VAR_ENTRY_H
