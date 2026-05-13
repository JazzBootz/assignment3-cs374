#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdbool.h>

#define MAX_ARGS 512 //max arguments for command prompt

volatile sig_atomic_t pending_sigtstp = 0; //used to toggle SIGTSTP
bool allowBackground = true; //also used for SIGTSTP

//struct for storing command line information
struct CommandLine {
    
    char* command;
    int argc;
    char* argv[MAX_ARGS];
    char* input;
    bool isInput;
    char* output;
    bool isOutput;
    bool background;

};


//function that expands $$ into the shell's pid (Part 3)
char* expansionOfVariable(char* token, pid_t shell_pid) {
    int newStrLen = strlen(token) + sizeof(shell_pid); //length with pid
    char* newStr = (char*) malloc(newStrLen); //allocates space

    strcpy(newStr, token); //copies original into new
    char* dollarSigns = strstr(newStr, "$$"); //finds first $$
    while (dollarSigns != NULL) {
        //replaces the dollar signs with the shell pid
        sprintf(dollarSigns, "%d", shell_pid);
        dollarSigns = strstr(newStr, "$$"); //looks for subsequent iterations
    }

    return newStr;
}


//signal handler toggles for SIGTSTP (Step 8)
void sigtstp_handler(int signum) {
    pending_sigtstp = 1; //sets flag
}


//main function
int main() {
    //signal related declarations
    struct sigaction sigint_action = {0}; //ctrl c
    struct sigaction sigtstp_action = {0}; //ctrl z
    struct sigaction ignore_action = {0}; //ignore
    sigint_action.sa_handler = SIG_DFL; //points to default functionality
    sigtstp_action.sa_handler = sigtstp_handler; //function pointer
    sigtstp_action.sa_flags = 0;
    sigfillset(&sigtstp_action.sa_mask);
    ignore_action.sa_handler = SIG_IGN; //points to ignore signal

    sigaction(SIGINT, &ignore_action, NULL); //smallsh ignores SIGINT
    sigaction(SIGTSTP, &sigtstp_action, NULL); //smallsh for SIGTSTP

    char* input; //user input
    size_t input_size = 2048;
    input = (char *)malloc(input_size);
    int status = 0; //used to print status with status command
    int backgroundPIDs[100]; //background process array
    int arrCounter = 0; //counter for said array
    pid_t shell_pid = getpid(); //gets shell's pid for variable expansion

    while (true) { //loops until user types exit
        //checks if background processes have finished completing
        for (int i = 0; i < arrCounter; i++) {
            //waitpid returns background pid if completed
            if (waitpid(backgroundPIDs[i], &status, WNOHANG) != 0) {
               
                if (WIFSIGNALED(status)) { //determines if killed by signal
                    printf("background pid %i is done: terminated by signal %d\n",
                            backgroundPIDs[i], WTERMSIG(status));
                    fflush(stdout);
                } else {
                    if (status != 0) {status = 1;}
                    printf("background pid %i is done: exit status %i\n",
                           backgroundPIDs[i], status);
                    fflush(stdout);
                }
                
                for (int j = i; j < arrCounter; j++) {
                    //removes completed PID from array and decrements count
                    backgroundPIDs[j] = backgroundPIDs[j+1];
                }
                arrCounter--;
            }
        }

        //checks if CTRL+Z was pressed
        if (pending_sigtstp) { //checks flag set by signal handler
            if (allowBackground) {
                printf("Entering foreground-only mode (& is now ignored)\n");
                fflush(stdout);
                allowBackground = false; //flips toggle
            } else {
                printf("Exiting foreground-only mode\n");
                fflush(stdout);
                allowBackground = true; //flips toggle
            }
            pending_sigtstp = 0; //reseting flag
        }

        printf(": "); //display prompt
        fflush(stdout); //ensures text printed immediately

        //user input
        if (getline(&input, &input_size, stdin) == -1) {
            if (errno == EINTR) { //clears stdin if error with CTRL+Z
                clearerr(stdin);
                continue;
            } else {
                break;
            }
        }
        
        char* token = strtok(input, " \n"); //tokenizes input
        struct CommandLine* currLine = malloc(sizeof(struct CommandLine));

        currLine->argc = 0;
        currLine->command = token; //sets command in struct
        
        //while loop for setting arguments
        while (token != NULL && currLine->argc < MAX_ARGS - 1) {
            
            //checks if input, output
            if (strcmp(token, "<") == 0 || strcmp(token, ">") == 0) {
                break;
            }

            //calls variable expansion for each variable
            token = expansionOfVariable(token, shell_pid);
            
            currLine->argv[currLine->argc] = token; //adds arguments to argv
            token = strtok(NULL, " \n"); //iterates through tokens
            currLine->argc += 1;
        }

        //checks for background without input/output
        if (strcmp(currLine->argv[currLine->argc - 1], "&") == 0) {
            //removes & from args if background indicator
            currLine->argv[currLine->argc - 1] = NULL;
            currLine->argc -= 1;
            currLine->background = true;
        }
        
        currLine->argv[currLine->argc] = NULL; //mark end of args with NULL



        //while loop for setting input and output and background
        while (token != NULL) {
            //checks if input, output, or background
            if (strcmp(token, "<") == 0) { //for input
                token = strtok(NULL, " \n"); //iterates to next arg
                currLine->input = token;
                currLine->isInput = true;
                token = strtok(NULL, " \n"); //iterates again
            } else if (strcmp(token, ">") == 0) { //for output
                token = strtok(NULL, " \n");
                currLine->output = token;
                currLine->isOutput = true;
                token = strtok(NULL, " \n");
            } else if (strcmp(token, "&") == 0) { //for background (w/ I/O)
                currLine->background = true;
                token = strtok(NULL, " \n");
            }
        }

        /*
        
        BUILT IN COMMANDS
       
        */

        //handles blank line case
        if (currLine->argc == 0) {
            continue;
        }

        //handles comment case
        char* pre = "#";
        if (strncmp(pre, currLine->command, strlen(pre)) == 0) {
            continue;
        } 

        //handles exit command case
        if (currLine->argc > 0 && strcmp(currLine->command, "exit") == 0) {
            break;
        }

        //handles cd command case
        if (strcmp(currLine->command, "cd") == 0) {
            if (currLine->argc == 1) { //no args
                chdir(getenv("HOME"));
            } else if (currLine->argc == 2) { //one arg
                chdir(currLine->argv[1]);
            }
            continue; //returns cmd line
        }

        //handles status command case
        if (strcmp(currLine->command, "status") == 0) {
            if (status == 0 || status == 1) { //for statuses
                printf("exit status %i\n", status);
                fflush(stdout);
            } else { //for signals
                printf("terminated by signal %i\n", status);
                fflush(stdout);
            }
            continue; //returns cmd line
        }

        /*

        EXECUTING OTHER COMMANDS

        */

        pid_t pid = fork(); //forks child process

        if (pid == -1) {
            perror("fork"); //fork failed
            continue;
        }

        if (pid == 0) { //child process
            //preps to catch CTRL+C in foreground child processes
            if (currLine->background != true && allowBackground) {
                sigaction(SIGINT, &sigint_action, NULL); //default CTRL+C
            }
            sigaction(SIGTSTP, &ignore_action, NULL); //ignore CTRL+Z

            //input functionality
            if (currLine->isInput) {
                //opens file for reading only
                int fd = open(currLine->input, O_RDONLY, 0644);
                if (fd == -1) { //error handling 
                    printf("cannot open %s for input\n", currLine->input);
                    fflush(stdout);
                    status = 1;
                    _exit(1);
                } else {
                    dup2(fd, 0); //sets stdin to file
                }
            } else if (currLine->background && allowBackground) {
                //for background, sets input to dev/null
                int fd = open("/dev/null", O_RDONLY, 0644);
                dup2(fd, 0);
            }

            //output functionality
            if (currLine->isOutput) {
                //opens file for writing only
                int fd = open(currLine->output, 
                            O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (fd == -1) { //error handling 
                    printf("cannot open %s for output\n", currLine->output);
                    fflush(stdout);
                    _exit(1);
                } else {
                    dup2(fd, 1); //sets stdout to file
                }
            } else if (currLine->background && allowBackground) {
                //for background, sets output to dev/null
                int fd = open("/dev/null", O_WRONLY, 0644);
                dup2(fd, 1);
            }
            
            //execute command line
            if (execvp(currLine->command, currLine->argv) == -1) {
                status = 1; 
                perror("execvp"); //error handling
                _exit(1);
            } else {
                status = 0;
            }
            
        } else { //parent process
            sigaction(SIGINT, &ignore_action, NULL); //parent ignores SIGINT

            if (currLine->background && allowBackground) {//if backround process
                printf("background pid is %i\n", pid);
                fflush(stdout);
                backgroundPIDs[arrCounter] = pid;
                arrCounter++;
                continue;
            } else {
                pid_t wpid;

                //do-while ensures child process finishes even if CTRL+Z
                do {
                    //waits for child process to finish
                    wpid = waitpid(pid, &status, 0);
                } while (wpid == -1 && errno == EINTR);

                //repeat of code above for redundancy and safety in execution
                if (pending_sigtstp) {
                    if (allowBackground) {
                        printf("Entering foreground-only mode (& is now ignored)\n");
                        fflush(stdout);
                        allowBackground = false; //toggle
                    } else {
                        printf("Exiting foreground-only mode\n");
                        fflush(stdout);
                        allowBackground = true; //toggle
                    }
                    pending_sigtstp = 0; //reseting flag
                }

                if (WIFSIGNALED(status)) { //determines if killed by signal
                    printf(" terminated by signal %d\n", WTERMSIG(status));
                    fflush(stdout);
                } else {
                    if (status != 0) {status = 1;}
                }
            }
        }
    }

    return 0; //safe exit
}
