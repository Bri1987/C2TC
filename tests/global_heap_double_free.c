#include <stdlib.h>
static int *saved;
int main(void) { saved = malloc(sizeof(int)); free(saved); free(saved); return 0; }
