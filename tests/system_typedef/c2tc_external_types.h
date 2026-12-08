#ifndef C2TC_TEST_EXTERNAL_TYPES_H
#define C2TC_TEST_EXTERNAL_TYPES_H
typedef int *ExternalPointer;
typedef ExternalPointer ExternalAlias;
typedef const int *ExternalConstPointer;
typedef int (*ExternalOperation)(int);
#endif
