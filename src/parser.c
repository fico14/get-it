#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <errno.h>
#include <string.h>

#include "parser.h"
#include "list.h"

#define HTTPS_PART	"https://www.telegram.hr"
#define PATTERN		"href=\"/telesport/"

static const char *blacklist[] = {
				"https://www.telegram.hr/telesport/",
				"https://www.telegram.hr/telesport/na-prvu/",
				"https://www.telegram.hr/telesport/price-telesport/",
				"https://www.telegram.hr/telesport/analize/",
				"https://www.telegram.hr/telesport/kolumne/",
				NULL
				};

struct list_head article_links = LIST_INIT;

static int link_blacklisted(char *link)
{
	int i = 0;

	while(blacklist[i] != NULL)
		if (strcmp(link, blacklist[i++]) == 0)
			return 1;
	return 0;
}

static int add_link(char *matching)
{
	char *start = matching + strlen("href=\"");
	char *end = strstr(start, "\"");
	int sz = strlen(HTTPS_PART) + end - start + 1;
	int ret = 0;
	char *link = NULL;

	link = malloc(sz);
	if (!link) {
		printf("Malloc failed, %m\n");
		return -errno;
	}

	memset(link, 0, sz);

	strcpy(link, HTTPS_PART);
	strncpy(link + strlen(HTTPS_PART), start, end - start);

	if (list_contains(&article_links, link) || link_blacklisted(link)) {
		free(link);
		return 0;
	}

	ret = list_add(&article_links, link);
	if (ret) {
		printf("list_add failed, %d\n", ret);
		free(link);
		return ret;
	}
#ifdef DEBUG
	printf("Complete link: %s \n", link);
#endif
	return 0;
}

static int fill_list(char *content)
{
	char *tmp = content;
	char *matching = NULL;

	while(1) {
		matching = strstr(tmp, PATTERN);
		if (!matching)
			return 0;

		add_link(matching);
		tmp = matching + strlen("href=\"");
	}

	return 0;
}

struct list_head *parse_home(int fd, long size) {
#ifdef DEBUG
	printf("Pattern: %s", PATTERN);
#endif
	int ret = 0;
	char *content = NULL;

	content = malloc(size);
	if (!content) {
		printf("Couldn't allocate memory, -%m\n");
		return NULL;
	}

	/*
	 * TODO: see if we can mmap() home.html so that we don't need to
	 * read the whole file and allocate memory by ourselves
	 */
	ret = read(fd, content, size);
	if (ret == -1) {
		printf("Error during file reading. Home size = %ld, ret = -%m",
			size);
		free(content);
		return NULL;
	}
#ifdef DEBUG
	printf("%s\n", content);
	fflush(stdout);
#endif

	ret = fill_list(content);

	free(content);
	return &article_links;
}
