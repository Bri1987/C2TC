#include <math.h>
extern double (*shared_cosine(void))(double);
int main(void) {
    double (*local)(double) = cos;
    double (*other)(double) = shared_cosine();
    /* TrustC 禁止不同签名之间的函数指针转换（Manual 第 9 节）。 */
    return other != local || other(0.0) != 1.0;
}
