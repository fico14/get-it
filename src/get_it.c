#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <curl/curl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>

#include "parser.h"
#include "list.h"

#define MAX_NUM_TABS 	20
#define URL_LENGTH 	200
#define INPUT_LEN 	256

#define TELESPORT_URL	"https://www.telegram.hr/telesport/"
#define HTTPS_PART 	"https://www.telegram.hr/"
#define BANNER  "******************************************************************\n"\
		"**************** get_it, Telesport Cracker v2.1 ******************\n"\
		"******************************************************************\n"

static int home_fd;
static char articles[MAX_NUM_TABS][20];
static int fd[MAX_NUM_TABS] = {0};
static int pids[MAX_NUM_TABS] = {0};
static int n_procs = 0;
static CURL *curl;

void sighandler(int signal)
{
	(void) signal;

	curl_easy_cleanup(curl);

	for(int i = 0; i < n_procs; i++) {
		kill(pids[i], SIGKILL);
		remove(articles[i]);
	}

	exit(0);
}

static long get_file_size(const char *filename)
{
	struct stat fs;

	if (stat(filename, &fs))
		return -errno;

	return fs.st_size;
}

void print_article_name(char *link)
{
	char *tmp = link + strlen(HTTPS_PART) + 1;
	tmp = strstr(tmp, "/");
	tmp++;
	tmp = strstr(tmp, "/");
	tmp++;

	while(*tmp && *tmp != '/') {
		if (*tmp == '-') {
			printf(" ");
		} else {
			printf("%c", *tmp);
		}
		tmp++;
	}

	printf("\n");
}

static void print_menu(struct list_head *list)
{
	struct list *tmp = list->next;
	int i = 1;

	printf("%s", BANNER);
	printf("Available articles: \n");

	while(tmp) {
		printf("%d) ", i++);
		print_article_name(tmp->link);
		tmp = tmp->next;
	}
	printf("\nFor exit press \'Ctrl+C:\'\n\n");
}

static size_t write_home(void *ptr, size_t sz, size_t nmemb)
{
	int buff_size = sz * nmemb;
	return write(home_fd, ptr, buff_size);
}

static size_t writefunc(void *ptr, size_t size, size_t nmemb)
{
	int buff_size = size * nmemb;
	return write(fd[n_procs], ptr, buff_size);
}

int main(int argc, char **argv)
{
	CURLcode res;
	char cmd[80] = {0};
	char *url = NULL;
	char *home = "home.html";
	pid_t pid;
	int size = 0;
	uint32_t article_num = 0;
	char input[INPUT_LEN] = {0};
	int ret = 0;
	struct list_head *list = NULL;
	struct sigaction sa;

	(void) argc;
	(void) argv;

	sa.sa_handler = sighandler;
	sigaction(SIGINT, &sa, NULL);

	home_fd = open(home, O_CREAT | O_RDWR | O_APPEND, 0644);
	if (home_fd == -1) {
		printf("Could not create file, err = %d\n", -errno);
		goto exit;
	}

	curl = curl_easy_init();
	if (!curl) {
		printf("Error in library\n");
		close(home_fd);
		remove(home);
		goto exit;
	}

	curl_easy_setopt(curl, CURLOPT_URL, TELESPORT_URL);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_home);
	res = curl_easy_perform(curl);
	if (res) {
		printf("Error in library, err = %d ...\n", res);
		close(home_fd);
		remove(home);
		goto exit;
	}

	/*
	 * Move file pointer to the start after it is written so we can read
	 * it from the start
	 */
	lseek(home_fd, 0, SEEK_SET);

	size = get_file_size(home);
	if (size < 0) {
		printf("Cannot stat %s, %d", home, size);
		close(home_fd);
		remove(home);
		goto exit;
	}

	/*
	 * TODO: move list of articles from the parser to this file. Parser
	 * doesn't need to hold references to article links.
	 * It should just parse things ...
	 */
	list = parse_home(home_fd, size);
	if (!list) {
		printf("Parsing error\n");
		close(home_fd);
		remove(home);
		goto exit;
	}

	close(home_fd);
	remove(home);

	print_menu(list);

	while(1) {
		printf("Enter article number: ");

		/*
		 * If  a  newline  is  read,  it is stored into the buffer.
		 * A terminating null byte ('\0') is stored after the last
		 * character in the buffer.
		 */
		if (fgets(input, INPUT_LEN - 2, stdin) == NULL) {
			printf("Error while reading input, err = -%m!\n");
			goto exit;
		}

		ret = sscanf(input, "%u", &article_num);
		if (ret != 1) {
			printf("Invalid input!\n");
			memset(input, 0, INPUT_LEN);
			continue;
		}

		if (article_num < 1 || article_num > list->count) {
			printf("Article %u doesn't exist!\n", article_num);
			memset(input, 0, INPUT_LEN);
			continue;
		}

		if (n_procs == MAX_NUM_TABS) {
			printf("No more tabs can be open.\n");
			goto exit;
		}

		url = list_get(article_num - 1, list);
		if (!url) {
			printf("Invalid URL ...\n");
			continue;
		}

		sprintf(articles[n_procs], "%d.html", n_procs);
		fd[n_procs] = open(articles[n_procs],
				   O_CREAT | O_RDWR | O_APPEND, 0644);
		if (fd[n_procs] == -1) {
			printf("Could not create file, err = -%m\n");
			goto exit;
		}

		curl_easy_setopt(curl, CURLOPT_URL, url);
		curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writefunc);

		res = curl_easy_perform(curl);
		if (res) {
			printf("Invalid URL ...\n");
			close(fd[n_procs]);
			continue;
		}

		/*
		 * Close when we're done with writing ...
		 */
		close(fd[n_procs]);

		pid = fork();
		switch(pid) {
			case -1:   // fork failed
				printf("fork() failed, -%m\n");
				break;

			case 0:    // child process
				memset(cmd, 0, 80);
				sprintf(cmd, "xdg-open %s > /dev/null 2>&1",
						articles[n_procs]);
				system(cmd);
				exit(0);
				break;

			default:
#ifdef DEBUG
				printf("child PID: %d\n", pid);
#endif
				pids[n_procs++] = pid;
				break;
		}

		if (n_procs == MAX_NUM_TABS) {
			printf("Max number of open tabs reached.\n"
				"No more tabs can be open.\n");
		}
	}

exit:
	printf("Exiting ...\n");

	curl_easy_cleanup(curl);
	for(int i = 0; i < n_procs; i++) {
		kill(pids[i], SIGKILL);
		remove(articles[i]);
#ifdef DEBUG
		printf("Deleted %s\n", articles[i]);
#endif
	}

	if (list)
		list_destroy(list);

	return 0;
}
