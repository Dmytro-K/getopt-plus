#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <getopt.h>

#include "getopt-plus.h"

/**
 * Append an argument string to a linked list.
 *
 * The string itself is not copied and remains owned by the caller.
 *
 * @param lst Existing list head, or NULL to create a list.
 * @param arg Argument string to append.
 * @return Head of the resulting list.
 */
static arg_list_t *arg_list_put(arg_list_t *lst, const char *arg)
{
    arg_list_t *node = malloc(sizeof(arg_list_t));
    if (NULL == node)
    {
        /* Out of memory: drop this argument rather than crash. */
        return lst;
    }

    node->head = arg;
    node->next = NULL;

    if (NULL == lst)
    {
        return node;
    }

    arg_list_t *tail = lst;
    for (; NULL != tail->next; tail = tail->next)
    {
        ;
    }
    tail->next = node;

    return lst;
}

/**
 * Release every node in an argument list.
 *
 * Stored argument strings are not released.
 *
 * @param lst List head, or NULL for an empty list.
 */
static void arg_list_free(arg_list_t *lst)
{
    for (arg_list_t *tmp = lst; NULL != lst; lst = tmp)
    {
        tmp = lst->next;
        free(lst);
    }
}

void args_cleanup(arg_t args[])
{
    for (size_t i = 0; ((NULL != args[i].c) || (NULL != args[i].opt.name)); ++i)
    {
        arg_list_free(args[i].arg);
    }
}

/**
 * Print command usage and all configured options to a stream.
 *
 * @param out Destination stream.
 * @param prog Program name displayed in the usage prefix.
 * @param args Sentinel-terminated option definitions.
 * @param posargs_names Sentinel-terminated positional argument names, or NULL.
 */
static void args_fprint_usage(FILE *out, const char *prog, const arg_t args[],
                              const char *posargs_names[])
{
    fprintf(out, "Usage: %s [OPTIONS]", (NULL != prog) ? prog : "program");
    if (NULL != posargs_names)
    {
        for (size_t i = 0; NULL != posargs_names[i]; ++i)
        {
            fprintf(out, " %s", posargs_names[i]);
        }
    }
    fprintf(out, "\n");

    fprintf(out, "Options:\n");
    for (size_t i = 0; ((NULL != args[i].c) || (NULL != args[i].opt.name)); ++i)
    {
        fprintf(out, "  ");

        if (NULL != args[i].c)
        {
            fprintf(out, "-%c", args[i].c[0]);
        }
        else
        {
            fprintf(out, "  ");
        }

        if (NULL != args[i].opt.name)
        {
            fprintf(out, "%c --%-10s", ((NULL == args[i].c) ? ' ' : ','), args[i].opt.name);
        }
        else
        {
            fprintf(out, "    %-10s", "");
        }

        if (NULL != args[i].help)
        {
            fprintf(out, "\t%s", args[i].help);
        }

        fprintf(out, "\n");
    }

    fprintf(out, "  -h, --%-10s\tPrint this help\n", "help");
}

void args_print_usage(const char *prog, const arg_t args[], const char *posargs_names[])
{
    args_fprint_usage(stdout, prog, args, posargs_names);
}

int args_parse(int argc, char **argv, arg_t args[], const char *posargs_names[],
               const char *posargs[], int posargs_min)
{
    size_t short_count = 0;
    size_t short_size = 0;
    size_t long_count = 0;
    size_t count;
    bool err = false;
    int help = 0;
    for (count = 0;; ++count)
    {
        if ((NULL == args[count].c) && (NULL == args[count].opt.name))
        {
            break;
        }
        if (NULL != args[count].c)
        {
            ++short_count;
            short_size += strlen(args[count].c);
        }
        if (NULL != args[count].opt.name)
        {
            long_count++;
        }
    }

    struct option *long_options = malloc(sizeof(struct option) * (long_count + 2));
    if (NULL == long_options)
    {
        return -2;
    }
    for (size_t i = 0, j = 0; i < long_count; ++i, ++j)
    {
        while (NULL == args[j].opt.name)
        {
            ++j;
        }
        long_options[i] = args[j].opt;
        long_options[i].val = (1 << 24) + (int)j;
    }

    long_options[long_count].name = "help";
    long_options[long_count].has_arg = no_argument;
    long_options[long_count].flag = &help;
    long_options[long_count].val = 1;

    memset(&long_options[long_count + 1], 0, sizeof(long_options[long_count + 1]));

    char *short_options = malloc(short_size + 2);
    if (NULL == short_options)
    {
        free(long_options);
        return -2;
    }
    size_t short_pos = 0;
    for (size_t i = 0, j = 0; i < short_count; ++i, ++j)
    {
        while (NULL == args[j].c)
        {
            ++j;
        }
        const size_t len = strlen(args[j].c);
        memcpy(short_options + short_pos, args[j].c, len);
        short_pos += len;
    }

    short_options[short_pos] = 'h';
    short_options[short_pos + 1] = '\0';

    while (1)
    {
        int option_index = 0;

        int c = getopt_long(argc, argv, short_options, long_options, &option_index);

        if (-1 == c)
        {
            break;
        }
        else if ('h' == c)
        {
            help = 1;
            break;
        }
        else if ('?' == c)
        {
            err = true;
            break;
        }
        else if (0 == c)
        {
            /*
             * A flag-style long option (opt.flag != NULL): getopt_long
             * stored opt.val into *flag and returned 0. It is handled by
             * the flag-restore loop below; there is nothing to match here.
             */
        }
        else
        {
            if (c < (1 << 24))
            {
                for (size_t i = 0; i < count; ++i)
                {
                    /* c is an unsigned-char value; cast to match bytes >= 0x80. */
                    if ((NULL != args[i].c) && (c == (unsigned char)args[i].c[0]))
                    {
                        ++args[i].count;
                        if (NULL != optarg)
                        {
                            args[i].arg = arg_list_put(args[i].arg, optarg);
                        }
                    }
                }
            }
            else
            {
                size_t i = (size_t)c - (1 << 24);
                ++args[i].count;
                if (NULL != optarg)
                {
                    args[i].arg = arg_list_put(args[i].arg, optarg);
                }
            }
        }

        for (size_t i = 0; i < count; ++i)
        {
            if ((NULL != args[i].opt.name) && (NULL != args[i].opt.flag))
            {
                if (args[i].opt.flag[0] == ((int)i + (1 << 24)))
                {
                    args[i].opt.flag[0] = args[i].opt.val;
                    ++args[i].count;
                    if (NULL != optarg)
                    {
                        args[i].arg = arg_list_put(args[i].arg, optarg);
                    }
                }
            }
        }
    }

    free(long_options);
    free(short_options);

    int posargs_count = 0;
    if ((NULL != posargs_names) && (NULL != posargs))
    {
        if (argc > optind)
        {
            int poscount = argc - optind;
            for (int i = 0; (i < poscount) && (NULL != posargs_names[i]); ++i)
            {
                posargs[i] = argv[optind + i];
                ++posargs_count;
            }
        }
    }

    /* Enforce the minimum even when no posargs buffer was supplied. */
    if (posargs_count < posargs_min)
    {
        err = true;
    }

    if (0 != help)
    {
        args_print_usage(argv[0], args, posargs_names);
        return ARGS_HELP;
    }
    if (false != err)
    {
        args_fprint_usage(stderr, argv[0], args, posargs_names);
        return -1;
    }

    return posargs_count;
}

void args_dbg(const arg_t args[])
{
    for (size_t i = 0; ((NULL != args[i].c) || (NULL != args[i].opt.name)); ++i)
    {
        printf("%s - ", (NULL != args[i].c ? args[i].c : ""));
        printf("%s: ", (NULL != args[i].opt.name ? args[i].opt.name : ""));
        printf("count: %u ", args[i].count);
        printf("args: ");
        for (arg_list_t *lst = args[i].arg; NULL != lst; lst = lst->next)
        {
            printf("%p(%s) ", lst->head, lst->head);
        }
        printf("\n");
    }
}
