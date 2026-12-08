#pragma once
typedef struct Private Private;
typedef struct Box { Private *pointer; } Box;
Box create(void);
int inspect(const Box *box);
void destroy(Box *box);
