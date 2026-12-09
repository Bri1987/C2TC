#pragma once
typedef struct Private Private;
typedef struct Box { Private *pointer; } Box;
static inline int box_has_pointer(const Box *box) { return box->pointer != 0; }
Box create(void);
int inspect(const Box *box);
void destroy(Box *box);
