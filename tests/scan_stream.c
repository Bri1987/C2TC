#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>

int main(void) {
  int pipefd[2];
  assert(pipe(pipefd) == 0);
  const char input[] = "  -31 1.25!abc, xyz\0q |ok;Z\0H";
  assert(write(pipefd[1], input, sizeof(input) - 1) == sizeof(input) - 1);
  assert(close(pipefd[1]) == 0);
  FILE *file = fdopen(pipefd[0], "r");
  assert(file != NULL);

  int number = 0, count = 0;
  double decimal = 0;
  assert(fscanf(file, " %d %le%n?", &number, &decimal, &count) == 2);
  assert(number == -31 && decimal == 1.25 && count == 10);
  assert(fgetc(file) == '!');
  char letters[8] = {0};
  assert(fscanf(file, "%[a-z]", letters) == 1 && strcmp(letters, "abc") == 0);
  assert(fgetc(file) == ',');
  char word[8] = "ABCDEFG";
  assert(fscanf(file, "%s%n", word, &count) == 1 && count == 6);
  assert(memcmp(word, "xyz\0q\0", 6) == 0 && word[6] == 'G');

  wchar_t wide[4] = {0};
  assert(fscanf(file, " |%2ls;", wide) == 1 && wide[0] == L'o' && wide[1] == L'k');
  char raw[4] = {0};
  assert(fscanf(file, "%3c", raw) == 1 && memcmp(raw, "Z\0H", 3) == 0);
  assert(fscanf(file, "%d", &number) == EOF && feof(file));
  assert(fclose(file) == 0);
  puts("scanf stream matched");
  return 0;
}
