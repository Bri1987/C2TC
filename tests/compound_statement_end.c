int main(void) { int *p = ({ int *inner = (int[]){3}; inner; }); return *p; }
