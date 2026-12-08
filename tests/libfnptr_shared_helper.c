#include <math.h>
double (*shared_cosine(void))(double) { return &cos; }
