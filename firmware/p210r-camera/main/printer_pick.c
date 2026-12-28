#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "printer_pick.h"

static const char PREFIX[] = "kodak instant";

bool printer_name_matches(const char *name)
{
    if (!name) {
        return false;
    }
    for (size_t i = 0; PREFIX[i]; i++) {
        if (tolower((unsigned char)name[i]) != PREFIX[i]) {
            return false;   /* also stops at the end of a shorter name */
        }
    }
    return true;
}

bool printer_list_add(printer_list_t *l, const uint8_t addr[6], const char *name)
{
    if (!printer_name_matches(name)) {
        return false;
    }
    for (int i = 0; i < l->n; i++) {
        if (memcmp(l->items[i].addr, addr, 6) == 0) {
            return false;
        }
    }
    if (l->n >= PRINTER_MAX) {
        return false;
    }
    printer_t *p = &l->items[l->n++];
    memcpy(p->addr, addr, 6);
    snprintf(p->name, sizeof(p->name), "%s", name);
    return true;
}

void printer_label(const printer_t *p, char *buf, size_t n)
{
    const char *dash = strrchr(p->name, '-');
    if (dash) {
        while (*++dash == ' ') {
        }
        if (*dash) {
            snprintf(buf, n, "%s", dash);
            return;
        }
    }
    snprintf(buf, n, "%02X%02X", p->addr[4], p->addr[5]);
}
