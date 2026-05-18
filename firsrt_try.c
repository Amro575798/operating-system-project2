/***************************************************************************//**
  @file         main.c
  @brief        Extended LSH (Libstephen SHell) with pwd, echo, history, env, export, unset
*******************************************************************************/

#include <sys/wait.h>
#include <sys/types.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define MAX_HISTORY 100
char *history[MAX_HISTORY];
int history_count = 0;

/*
  Function Declarations for builtin shell commands:
 */
int lsh_cd(char **args);
int lsh_help(char **args);
int lsh_exit(char **args);
int lsh_pwd(char **args);
int lsh_echo(char **args);
int lsh_history(char **args);
int lsh_env(char **args);
int lsh_export(char **args);
int lsh_unset(char **args);

/*
  List of builtin commands, followed by their corresponding functions.
 */
char *builtin_str[] = {
  "cd",
  "help",
  "exit",
  "pwd",
  "echo",
  "history",
  "env",
  "export",
  "unset"
};

int (*builtin_func[]) (char **) = {
  &lsh_cd,
  &lsh_help,
  &lsh_exit,
  &lsh_pwd,
  &lsh_echo,
  &lsh_history,
  &lsh_env,
  &lsh_export,
  &lsh_unset
};

int lsh_num_builtins() {
  return sizeof(builtin_str) / sizeof(char *);
}

/*
  Builtin function implementations.
*/

int lsh_cd(char **args) {
  if (args[1] == NULL) {
    fprintf(stderr, "lsh: expected argument to \"cd\"\n");
  } else {
    if (chdir(args[1]) != 0) {
      perror("lsh");
    }
  }
  return 1;
}

int lsh_help(char **args) {
  printf("Extended LSH Shell\n");
  printf("Built-in commands:\n");
  for (int i = 0; i < lsh_num_builtins(); i++) {
    printf("  %s\n", builtin_str[i]);
  }
  printf("Use external programs via execvp.\n");
  return 1;
}

int lsh_exit(char **args) {
  return 0;
}

int lsh_pwd(char **args) {
  char cwd[1024];
  if (getcwd(cwd, sizeof(cwd)) != NULL) {
    printf("%s\n", cwd);
  } else {
    perror("lsh: getcwd");
  }
  return 1;
}

int lsh_echo(char **args) {
  for (int i = 1; args[i] != NULL; i++) {
    printf("%s", args[i]);
    if (args[i+1] != NULL) printf(" ");
  }
  printf("\n");
  return 1;
}

void add_history(char *line) {
  if (history_count < MAX_HISTORY) {
    history[history_count++] = strdup(line);
  }
}

int lsh_history(char **args) {
  for (int i = 0; i < history_count; i++) {
    printf("%d %s\n", i+1, history[i]);
  }
  return 1;
}

extern char **environ;

int lsh_env(char **args) {
  for (char **env = environ; *env != NULL; env++) {
    printf("%s\n", *env);
  }
  return 1;
}

int lsh_export(char **args) {
  if (args[1] == NULL) {
    fprintf(stderr, "lsh: export requires VAR=VALUE\n");
    return 1;
  }
  char *eq = strchr(args[1], '=');
  if (!eq) {
    fprintf(stderr, "lsh: invalid format, use VAR=VALUE\n");
    return 1;
  }
  *eq = '\0';
  char *var = args[1];
  char *value = eq + 1;
  if (setenv(var, value, 1) != 0) {
    perror("lsh: setenv");
  }
  return 1;
}

int lsh_unset(char **args) {
  if (args[1] == NULL) {
    fprintf(stderr, "lsh: unset requires VAR\n");
    return 1;
  }
  if (unsetenv(args[1]) != 0) {
    perror("lsh: unsetenv");
  }
  return 1;
}

/**
  @brief Launch a program and wait for it to terminate.
 */
int lsh_launch(char **args) {
  pid_t pid;
  int status;
  pid = fork();
  if (pid == 0) {
    if (execvp(args[0], args) == -1) {
      perror("lsh");
    }
    exit(EXIT_FAILURE);
  } else if (pid < 0) {
    perror("lsh");
  } else {
    do {
      waitpid(pid, &status, WUNTRACED);
    } while (!WIFEXITED(status) && !WIFSIGNALED(status));
  }
  return 1;
}

int lsh_execute(char **args) {
  if (args[0] == NULL) return 1;
  for (int i = 0; i < lsh_num_builtins(); i++) {
    if (strcmp(args[0], builtin_str[i]) == 0) {
      return (*builtin_func[i])(args);
    }
  }
  return lsh_launch(args);
}

char *lsh_read_line(void) {
#define LSH_RL_BUFSIZE 1024
  int bufsize = LSH_RL_BUFSIZE;
  int position = 0;
  char *buffer = malloc(sizeof(char) * bufsize);
  int c;
  if (!buffer) {
    fprintf(stderr, "lsh: allocation error\n");
    exit(EXIT_FAILURE);
  }
  while (1) {
    c = getchar();
    if (c == EOF) exit(EXIT_SUCCESS);
    else if (c == '\n') {
      buffer[position] = '\0';
      return buffer;
    } else {
      buffer[position] = c;
    }
    position++;
    if (position >= bufsize) {
      bufsize += LSH_RL_BUFSIZE;
      buffer = realloc(buffer, bufsize);
      if (!buffer) {
        fprintf(stderr, "lsh: allocation error\n");
        exit(EXIT_FAILURE);
      }
    }
  }
}

#define LSH_TOK_BUFSIZE 64
#define LSH_TOK_DELIM " \t\r\n\a"

char **lsh_split_line(char *line) {
  int bufsize = LSH_TOK_BUFSIZE, position = 0;
  char **tokens = malloc(bufsize * sizeof(char*));
  char *token, **tokens_backup;
  if (!tokens) {
    fprintf(stderr, "lsh: allocation error\n");
    exit(EXIT_FAILURE);
  }
  token = strtok(line, LSH_TOK_DELIM);
  while (token != NULL) {
    tokens[position] = token;
    position++;
    if (position >= bufsize) {
      bufsize += LSH_TOK_BUFSIZE;
      tokens_backup = tokens;
      tokens = realloc(tokens, bufsize * sizeof(char*));
      if (!tokens) {
        free(tokens_backup);
        fprintf(stderr, "lsh: allocation error\n");
        exit(EXIT_FAILURE);
      }
    }
    token = strtok(NULL, LSH_TOK_DELIM);
  }
  tokens[position] = NULL;
  return tokens;
}

void lsh_loop(void) {
  char *line;
  char **args;
  int status;
  do {
    printf(" Amr & Amr > ");
    line = lsh_read_line();
    add_history(line);
    args = lsh_split_line(line);
    status = lsh_execute(args);
    free(args);
    free(line);
  } while (status);
}

int main(int argc, char **argv) {
  lsh_loop();
  return EXIT_SUCCESS;
}
