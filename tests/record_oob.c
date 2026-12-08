struct Frame { int values[2]; int tail; };
int main(void) { struct Frame value = {{3, 4}, 5}; int *array = value.values; return array[2]; }
