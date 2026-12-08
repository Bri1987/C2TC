#include <ifaddrs.h>
#include <stdio.h>

int main(void) {
    struct ifaddrs *head = NULL;
    if (getifaddrs(&head)) return 1;
    printf("fields:%d:%d\n", head->ifa_broadaddr == head->ifa_addr, head->ifa_data != NULL);
    freeifaddrs(head);
    return 0;
}
