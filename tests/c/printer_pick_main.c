/* Host harness: stdin lines "<12 hex addr> <name...>" are added in order;
 * prints "n=<count>" then one "<label>|<name>" line per printer. */
#include <stdio.h>
#include <string.h>
#include "printer_pick.h"

int main(void)
{
    printer_list_t l = {0};
    char line[128];
    while (fgets(line, sizeof(line), stdin)) {
        line[strcspn(line, "\n")] = 0;
        unsigned b[6];
        if (sscanf(line, "%2x%2x%2x%2x%2x%2x", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) != 6) continue;
        uint8_t a[6];
        for (int i = 0; i < 6; i++) a[i] = (uint8_t)b[i];
        printer_list_add(&l, a, strlen(line) > 13 ? line + 13 : "");
    }
    printf("n=%d\n", l.n);
    for (int i = 0; i < l.n; i++) {
        char label[16];
        printer_label(&l.items[i], label, sizeof(label));
        printf("%s|%s\n", label, l.items[i].name);
    }
    return 0;
}
