/* Reads a Hyundai/Kia radio update ("upgrade.lgu") and builds the emulated radio's internal drive from it. */
#ifndef PACKAGE_H
#define PACKAGE_H
#include <wchar.h>

typedef struct {
    const char *code;           /* LG's name of the car, as in model\<code>.upgrade */
    const wchar_t *name;
    int kia, number;            /* number = what the car's own controller tells the radio */
    const char *folders;        /* used if the update has no .upgrade file for this car */
} Car;
extern const Car cars[];
extern const int car_count;

int pkg_open(const wchar_t *path, const wchar_t **error);          /* 1 = open. Closes the one before. */
void pkg_close(void);
int pkg_is_open(void);
int pkg_has(const Car *c);                                         /* 1 = everything for this car is in the update */
/* Writes drive.img and NK.bin into the folder. progress runs from 0 to 1000; set *stop to give up. */
int pkg_build(const Car *c, const wchar_t *folder, volatile long *progress, volatile long *stop, const wchar_t **error);
#endif
