/*
   Dylan Mills
   Dylanm@pdx.edu
   CS333

   This file will make archives and is all about reading and writing files
 */

#include <stdio.h>
#include <stdlib.h>
#include <getopt.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <utime.h>
#include <errno.h>
#include <fcntl.h>
#include <md4.h>

#include "arvik.h"

#define BUF_SIZE 4096

// We need to prototype first!!!
static void show_help(void);
static void do_create(const char *archive_name, char **members, int member_count, int verbose);
static void do_extract(const char *archive_name, int verbose);
static void do_toc(const char *archive_name, int verbose);
static void do_validate(const char *archive_name);
void print_permissions(mode_t mode); //copied form mystat lab

// Define functions
static void show_help(void)
{
    printf("Usage: arvik-md4 -[cxtvVf:h] archive-file file...\n");
    printf("	-c           create a new archive file\n");
    printf("    -x           extract members from an existing archive file\n");
    printf("    -t           show the table of contents of archive file\n");
    printf("    -f filename  name of archive file to use\n");
    printf("    -V           Validate the md4 values for the header and data\n");
    printf("    -v           verbose output\n");
    printf("    -h           show help text\n");
}

void print_permissions(mode_t mode) {
    char perms[11];
    perms[0] = S_ISDIR(mode) ? 'd' :
        S_ISLNK(mode) ? 'l' :
        S_ISCHR(mode) ? 'c' :
        S_ISBLK(mode) ? 'b' :
        S_ISFIFO(mode)? 'p' :
        S_ISSOCK(mode)? 's' : '-';

    perms[1] = (mode & S_IRUSR) ? 'r' : '-';
    perms[2] = (mode & S_IWUSR) ? 'w' : '-';
    perms[3] = (mode & S_IXUSR) ? 'x' : '-';
    perms[4] = (mode & S_IRGRP) ? 'r' : '-';
    perms[5] = (mode & S_IWGRP) ? 'w' : '-';
    perms[6] = (mode & S_IXGRP) ? 'x' : '-';
    perms[7] = (mode & S_IROTH) ? 'r' : '-';
    perms[8] = (mode & S_IWOTH) ? 'w' : '-';
    perms[9] = (mode & S_IXOTH) ? 'x' : '-';
    perms[10] = '\0';
    printf("%s", perms + 1);
}

static void do_create(const char *archive_name, char **members, int member_count, int verbose)
{
    int fd;
    ssize_t bytes_written;
    int member_fd;
    ssize_t nread;
    unsigned char buf[BUF_SIZE];

    // First we should open the file if it exists
    if(archive_name)
    {
        fd = open(archive_name, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if(fd < 0) {
            perror("Open archive file");
            exit(CREATE_FAIL);
        }
    }
    else{
        fd = STDOUT_FILENO;
    }

    // Write arvik tag at the beginning
    bytes_written = write(fd, ARVIK_TAG, strlen(ARVIK_TAG));
    if(bytes_written != (ssize_t)strlen(ARVIK_TAG)){
        perror("Write ARVIK_TAG");
        exit(CREATE_FAIL);
    }

    // Do an edge case check of no members
    if(member_count == 0){
        if(verbose){
            printf("Created empty archive with tag %s.\n", ARVIK_TAG);
        }
        if(archive_name){
            close(fd);
        }
        return;
    }

    // Now add the files
    for( int i = 0; i < member_count; i++){
        char *filename = members[i];
        struct stat st;
        arvik_header_t header;
        arvik_footer_t footer;
        unsigned char md4_header[MD4_DIGEST_LENGTH];
        unsigned char md4_data[MD4_DIGEST_LENGTH];
        char md4_hex[MD4_DIGEST_LENGTH * 2 + 1];
        MD4_CTX ctx;
        int j;

        size_t name_len;

        if(stat(filename, &st) < 0){
            fprintf(stderr,"Error: Cannot stat %s\n", filename);
            continue;
        }
        if(verbose){
            printf("%s\n", filename);
        }


        // Lets do teh header metadata, arvik file data and footer
        memset(&header,' ', sizeof(header));

        //fill header with info (this ended up being more complicated)

        name_len = strlen(filename);
        if(name_len > ARVIK_NAME_LEN -2){
            name_len = ARVIK_NAME_LEN - 2;
        }
        memset(header.arvik_name, ' ', ARVIK_NAME_LEN);
        memcpy(header.arvik_name, filename, name_len);
        //sprintf(header.arvik_name, "%-*s", ARVIK_NAME_LEN - 1, filename);
        //header.arvik_name[strlen(filename)] = ARVIK_NAME_TERM;
        header.arvik_name[name_len] = ARVIK_NAME_TERM;


        #define FILL_FIELD(field, fmt, ...)                           \
            do {                                                      \
                snprintf(field, sizeof(field), fmt, __VA_ARGS__);     \
                for (size_t k = 0; k < sizeof(field); k++)            \
                    if (field[k] == '\0') field[k] = ' ';             \
            } while (0)

        FILL_FIELD(header.arvik_date, "%-*ld", ARVIK_DATE_LEN - 2, (long)st.st_mtime);
        FILL_FIELD(header.arvik_uid,  "%-*d",   ARVIK_UID_LEN  - 2, st.st_uid);
        FILL_FIELD(header.arvik_gid,  "%-*d",   ARVIK_GID_LEN  - 2, st.st_gid);
        FILL_FIELD(header.arvik_mode, "%-*o",   ARVIK_MODE_LEN - 2, st.st_mode);
        FILL_FIELD(header.arvik_size, "%-*ld", ARVIK_SIZE_LEN - 2, (long)st.st_size);

        memcpy(header.arvik_term, ARVIK_TERM, ARVIK_TERM_LEN);
        
        /*
        sprintf(header.arvik_date, " %-*ld", ARVIK_DATE_LEN - 2, (long)st.st_mtime);
        sprintf(header.arvik_uid, " %*d", ARVIK_UID_LEN - 2, st.st_uid);
        sprintf(header.arvik_gid, " %*d", ARVIK_GID_LEN - 2, st.st_gid);
        sprintf(header.arvik_mode, " %*o", ARVIK_MODE_LEN - 2, st.st_mode);
        sprintf(header.arvik_size, " %-*ld", ARVIK_SIZE_LEN - 2, (long)st.st_size);
        memcpy(header.arvik_term, ARVIK_TERM, ARVIK_TERM_LEN);

        */
        //We should have all the infor so lets write it to the file
        //     if the sizes don't match we have an issue writing
        if(write(fd, &header, sizeof(header)) != sizeof(header)){ 
            perror("write header");
            exit(CREATE_FAIL);
        }

        //We should now write the files data
        member_fd = open(filename, O_RDONLY);
        if(member_fd < 0){
            perror("open input file");
            continue;
        }

        while((nread = read(member_fd, buf, sizeof(buf))) > 0){
            if(write(fd, buf, nread) != nread){
                perror("write data");
                close(member_fd);
                exit(CREATE_FAIL);
            }
        }

        if(nread < 0){
            perror("read input file");
        }

        close(member_fd);

        //Frist print wasn't aligned so lets check for that
        if(st.st_size % 2 != 0){
            char pad = '\n';
            if(write(fd, &pad, 1) != 1){
                perror("write padding");
                exit(CREATE_FAIL);
            }
        }

        // this process of MD4 for header ('man md4' very helpful)
        MD4Init(&ctx);
        MD4Update(&ctx,(const unsigned char *) &header, sizeof(header));
        MD4Final(md4_header, &ctx);

        //To look like Jesse we want this converted to hex i believe
        for(j = 0; j < MD4_DIGEST_LENGTH; j++){
            sprintf(md4_hex + j * 2, "%02x", md4_header[j]);
        }
        memcpy(footer.md4sum_header, md4_hex, MD4_DIGEST_LENGTH * 2);

        // MD4 for data
        MD4Init(&ctx);
        member_fd = open(filename, O_RDONLY);
        if(member_fd >= 0){
            while((nread = read(member_fd, buf, sizeof(buf))) > 0){
                MD4Update(&ctx, buf, nread);
            }
            MD4Final(md4_data, &ctx);
            close(member_fd);
        }
        for(j = 0; j < MD4_DIGEST_LENGTH; j++){    
            sprintf(md4_hex + j * 2, "%02x", md4_data[j]);
        }
        memcpy(footer.md4sum_data, md4_hex, MD4_DIGEST_LENGTH * 2);

        //Arvik tag time
        memcpy(footer.arvik_term, ARVIK_TERM, ARVIK_TERM_LEN);

        //Write footer
        if(write(fd, &footer, sizeof(footer)) != sizeof(footer)){
            perror("write footer");
            exit(CREATE_FAIL);
        }

        if(verbose){
            printf("Added %s to archive.\n", filename);
        }
    }

    // Close file
    if(archive_name){
        close(fd);
    }
}

static void do_extract(const char *archive_name, int verbose)
{
    int fd;
    int out_fd;
    ssize_t bytes_read;
    ssize_t nread;
    arvik_header_t header;
    arvik_footer_t footer;
    char tag[sizeof(ARVIK_TAG)];
    char buf[BUF_SIZE];
    char filename[ARVIK_NAME_LEN + 1];
    char *back_pos;
    long filesize;
    long remaining;
    struct utimbuf times;
    ssize_t fbytes;
    size_t chunk;
    ssize_t hbytes;

    // Start by opening our file. should be easy peasy by now!
    if(archive_name){
        fd = open(archive_name, O_RDONLY);
    }
    else{
        fd = STDIN_FILENO;
    }

    if(fd < 0){
        perror("Open archive");
        exit(EXTRACT_FAIL);
    }

    // Verify this file is indeed arvik
    bytes_read = read(fd, tag, strlen(ARVIK_TAG));
    if(bytes_read != (ssize_t)strlen(ARVIK_TAG)){
        fprintf(stderr, "Error: could not read Arvik tag sorry.\n");
        exit(EXTRACT_FAIL);
    }

    tag[bytes_read] = '\0';
    if(strcmp(tag, ARVIK_TAG) != 0){
        fprintf(stderr, "Error: %s is not an arvik archive.\n", archive_name);
        exit(EXTRACT_FAIL);
    }
    
    // Extracting time! extract each file from archive
    while (1) {
        hbytes = read(fd, &header, sizeof(header));
        if (hbytes == 0){
            break;
        }
        if (hbytes < 0) {
            perror("read header");
            exit(EXTRACT_FAIL);
        }
        if (hbytes != sizeof(header)) {
            fprintf(stderr, "Incomplete header read.\n");
            break;
        }
        
        
        memset(filename, 0, sizeof(filename));
        strncpy(filename, header.arvik_name, ARVIK_NAME_LEN);
        filename[ARVIK_NAME_LEN] = '\0';
        back_pos = strchr(filename, ARVIK_NAME_TERM);
        if (back_pos) *back_pos = '\0';

        header.arvik_size[ARVIK_SIZE_LEN - 1] = '\0';
        header.arvik_mode[ARVIK_MODE_LEN - 1] = '\0';
        header.arvik_date[ARVIK_DATE_LEN - 1] = '\0';

        filesize = strtol(header.arvik_size, NULL, 10);
        if (filesize < 0) filesize = 0;
        
        //Create or overwrite file now
        out_fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (out_fd < 0) {
            perror("Create output file");
            exit(EXTRACT_FAIL);
        }
        
        //Copy dem file baby
        remaining = filesize;
        while (remaining > 0) {
            chunk = (remaining < (long)sizeof(buf)) ? (size_t)remaining : sizeof(buf);
            nread = read(fd, buf, chunk);
            if (nread <= 0) break;
            if (write(out_fd, buf, nread) != nread) {
                perror("write output");
                close(out_fd);
                exit(EXTRACT_FAIL);
            }
            remaining -= nread;
        }
        
        // Adjust permission and timey time
        chmod(filename, (mode_t)strtol(header.arvik_mode, NULL, 8));
        times.actime = time(NULL);
        times.modtime = atol(header.arvik_date);
        utime(filename, &times);
        close(out_fd);

        if (filesize % 2 != 0) {
            char pad;
            if (read(fd, &pad, 1) != 1){
                break;
            }
        }

        fbytes = read(fd, &footer, sizeof(footer));
        if (fbytes != sizeof(footer)){
            break;
        }
        if (memcmp(footer.arvik_term, ARVIK_TERM, ARVIK_TERM_LEN) != 0){
            break;
        }

        if (verbose){
            printf("Extracted %s\n", filename);
            //Debug check because size was off initially
            //fprintf(stderr,
            //    "DEBUG: Finished %s | filesize=%ld | next file offset=%ld\n",
            //    filename, filesize, lseek(fd, 0, SEEK_CUR));
        }
    }

    if(archive_name){
        close(fd);
    }

}

static void do_toc(const char *archive_name, int verbose)
{
    int fd;
    ssize_t bytes_read;
    arvik_header_t header;
    arvik_footer_t footer;
    char buf[100];
    char *back_pos;
    char tag[strlen(ARVIK_TAG) + 1];
    struct passwd *pw;
    struct group *gr;
    struct tm *t;
    char timeBuf[64];
    time_t mtime;

    // Like usual we need to open first
    if(archive_name){
        fd = open(archive_name, O_RDONLY);
    }
    else{
        fd = STDIN_FILENO;
    }

    if(fd < 0){
        perror("open archive");
        exit(TOC_FAIL);
    }

    // Lets make sure the file has a arvik tag at top
    bytes_read = read(fd, tag, strlen(ARVIK_TAG));
    if(bytes_read != (ssize_t)strlen(ARVIK_TAG)){
        fprintf(stderr, "Error: Could not read the tag.\n");
        exit(TOC_FAIL);
    }

    // Make sure is Null term and is a proper string 
    tag[bytes_read] = '\0';
    if(strcmp(tag, ARVIK_TAG) != 0){
        fprintf(stderr, "Error: %s is not a valid archive.\n", archive_name);
        exit(TOC_FAIL);
    }

    // printf("Archive tag verified: %s", tag); (a check as we progress)

    while(read(fd, &header, sizeof(header)) == sizeof(header)){
        memset(buf, 0, sizeof(buf));
        strncpy(buf, header.arvik_name, ARVIK_NAME_LEN);
        if((back_pos = strchr(buf, ARVIK_NAME_TERM))){
            *back_pos = '\0';
        }
        lseek(fd, atoi(header.arvik_size) + (atoi(header.arvik_size) % 2), SEEK_CUR);
        if(read(fd, &footer, sizeof(footer)) != sizeof(footer)){
            break;
        }
        if(!verbose){
            printf("%s\n", buf);
        }
        else{
            // Header info
            printf("file name: %s\n", buf);
            printf("    mode:       ");
            print_permissions(strtol(header.arvik_mode, NULL, 8));
            printf("\n");

            pw = getpwuid(atoi(header.arvik_uid));
            gr = getgrgid(atoi(header.arvik_gid));

            printf("    uid:            %.*s  ",ARVIK_UID_LEN, header.arvik_uid);
            printf("%s\n", pw ? pw->pw_name : "unknown");

            printf("    gid:            %.*s  ",ARVIK_GID_LEN, header.arvik_gid);
            printf("%s\n", gr ? gr->gr_name : "unknown");

            printf("    size:              %ld  bytes\n",atol(header.arvik_size));

            mtime = atol(header.arvik_date);
            t = localtime(&mtime);
            strftime(timeBuf, sizeof(timeBuf), "%b %e %H:%M %Y", t);
            printf("    mtime:      %s\n", timeBuf);

            //Get some footer info now
            printf("    header md4: %.*s\n", MD4_DIGEST_LENGTH * 2, footer.md4sum_header);

            printf("    datamd4:    %.*s\n", MD4_DIGEST_LENGTH * 2, footer.md4sum_data);
        }


    }
    if(archive_name){
        close(fd);
    }
}

static void do_validate(const char *archive_name)
{
    int fd;
    ssize_t bytes_read;
    char tag[sizeof(ARVIK_TAG)];
    arvik_header_t header;
    arvik_footer_t footer;
    unsigned char buf[BUF_SIZE];
    MD4_CTX ctx;

    // Start like any good function with open! 
    if(archive_name){
        fd = open(archive_name, O_RDONLY);
    }
    else{
        fd = STDIN_FILENO;
    }

    if(fd < 0){
        perror("Open archive");
        exit(READ_FAIL);
    }

    // Verify tag for the last time
    bytes_read = read(fd, tag, strlen(ARVIK_TAG));
    if(bytes_read != (ssize_t)strlen(ARVIK_TAG)){
        fprintf(stderr,"Error: invalid ARVIK tag my friend\n");
        exit(BAD_TAG);
    }

    tag[bytes_read] = '\0';
    if(strcmp(tag, ARVIK_TAG) != 0){
        fprintf(stderr, "Error: %s is not a valid archive.\n", archive_name);
        exit(NO_ARCHIVE_NAME);
    }

    while(read(fd, &header, sizeof(header)) == sizeof(header)){
        char name[ARVIK_NAME_LEN + 1];
        char *back_pos;
        long filesize;
        long remaining;
        unsigned char md4_header_calc[MD4_DIGEST_LENGTH];
        unsigned char md4_data_calc[MD4_DIGEST_LENGTH];
        char md4_header_hex[MD4_DIGEST_LENGTH * 2 + 1];
        char md4_data_hex[MD4_DIGEST_LENGTH * 2 + 1];
        ssize_t chunk;
        int j;
        char footer_header_hex[MD4_DIGEST_LENGTH * 2 + 1];
        char footer_data_hex[MD4_DIGEST_LENGTH * 2 + 1];

        memset(name, 0, sizeof(name));
        strncpy(name, header.arvik_name, ARVIK_NAME_LEN);
        back_pos = strchr(name, ARVIK_NAME_TERM);
        if(back_pos){
            *back_pos = '\0';
        }

        filesize = strtol(header.arvik_size, NULL, 10);
        if(filesize < 0){
            filesize = 0;
        }
        
        //Recompute md4 stuff similar to when we did create
        MD4Init(&ctx);
        MD4Update(&ctx,(const unsigned char *) &header, sizeof(header));
        MD4Final(md4_header_calc, &ctx);

        //To look like Jesse we want this converted to hex i believe
        for(j = 0; j < MD4_DIGEST_LENGTH; j++){
            sprintf(md4_header_hex + j * 2, "%02x", md4_header_calc[j]);
        }
        md4_header_hex[MD4_DIGEST_LENGTH * 2] = '\0';

        MD4Init(&ctx);
        remaining = filesize;
        while(remaining > 0){
            chunk = (remaining < (long)sizeof(buf)) ? (ssize_t)remaining : (ssize_t)sizeof(buf);
            bytes_read = read(fd, buf, chunk);
            if(bytes_read <= 0)
            {
                break;
            }
            MD4Update(&ctx, buf, (size_t)bytes_read);
            remaining -= bytes_read;
        }
        MD4Final(md4_data_calc, &ctx);

        for (j = 0; j < MD4_DIGEST_LENGTH; j++) {
            sprintf(md4_data_hex + j * 2, "%02x", md4_data_calc[j]);
        }
        md4_data_hex[MD4_DIGEST_LENGTH * 2] = '\0';

        //Pad check check
        if(filesize % 2 != 0){
            char pad;
            read(fd, &pad, 1);
        }

    //Getting weird output for data validation so we are trying some stuff below to fix
    // UPDATE: the issue was not null term with '\0'.... ugh 
        // Read footer fields manually to avoid struct padding problems
    
        if (read(fd, footer.md4sum_header, MD4_DIGEST_LENGTH * 2) != MD4_DIGEST_LENGTH * 2) {
            break;
        }
        if (read(fd, footer.md4sum_data, MD4_DIGEST_LENGTH * 2) != MD4_DIGEST_LENGTH * 2) {
            break;
        }
        if (read(fd, footer.arvik_term, ARVIK_TERM_LEN) != ARVIK_TERM_LEN) {
            break;
        }

        memcpy(footer_header_hex, footer.md4sum_header, MD4_DIGEST_LENGTH * 2);
        memcpy(footer_data_hex, footer.md4sum_data, MD4_DIGEST_LENGTH * 2);
        footer_header_hex[MD4_DIGEST_LENGTH * 2] = '\0';
        footer_data_hex[MD4_DIGEST_LENGTH * 2] = '\0';

        //Print and comapare..or was it compare and print?
        printf("%-s\n", name);

        if(strcmp(md4_header_hex, footer_header_hex) != 0){
            printf("     **** header fails validation ****\n");
            printf("     header md4 content: %s\n", md4_header_hex);
            printf("     header md4 footer : %s\n", footer_header_hex);
        }
        else{
            printf("     header passes validation\n");
        }

        if(strcmp(md4_data_hex, footer_data_hex) != 0){
            printf("     **** data fails validation ****\n");
            printf("     data md4 content: %s\n", md4_data_hex);
            printf("     data md4 footer : %s\n", footer_data_hex);
        }
        else{
            printf("     data passes validation\n");
        }

    }
    if(archive_name){
        close(fd);
    }

}



int main(int argc, char *argv[])
{
    int opt = -1;
    var_action_t action = ACTION_NONE;
    int verbose_op = 0;
    char *archive_name = NULL;

    char **members = NULL;
    int member_count = 0;

    // Go through command line
    while((opt = getopt(argc, argv, ARVIK_OPTIONS)) != -1)
    {
        switch (opt)
        {
            case 'x':
                if(action != ACTION_NONE){
                    fprintf(stderr, "Error: multiple actions (-c -x -t)\n");
                    fflush(stderr);
                    exit(INVALID_CMD_OPTION);
                }
                action = ACTION_EXTRACT;
                break;

            case 'c':
                if(action != ACTION_NONE){
                    fprintf(stderr, "Error: multiple actions (-c -x -t)\n");
                    fflush(stderr);
                    exit(INVALID_CMD_OPTION);
                }
                action = ACTION_CREATE;
                break;

            case't':
                if(action != ACTION_NONE){
                    fprintf(stderr, "Error: multiple actions (-c -x -t)\n");
                    fflush(stderr);
                    exit(INVALID_CMD_OPTION);
                }
                action = ACTION_TOC;
                break;

            case 'V':
                if(action != ACTION_NONE){
                    fprintf(stderr, "Error: multiple actions (-c -x -t)\n");
                    fflush(stderr);
                    exit(INVALID_CMD_OPTION);
                }
                action = ACTION_VALIDATE;
                break;

            case 'v':
                verbose_op = 1;
                break;

            case 'f':
                archive_name = optarg;
                break;

            case 'h':
                show_help();
                return EXIT_SUCCESS;

            default:
                fprintf(stderr, "Invalid option.\n");
                show_help();
                exit(INVALID_CMD_OPTION);

        }
    }

    members = argv + optind;
    member_count = argc - optind;

    // Check if an action was given
    if(action == ACTION_NONE)
    {
        fprintf(stderr, "Error: no action was given. (-c -x -t -V).\n");
        exit(NO_ACTION_GIVEN);
    }

    // Now lets handle the action requested
    switch(action)
    {
        case ACTION_CREATE:
            do_create(archive_name, members, member_count, verbose_op);
            break;

        case ACTION_EXTRACT:
            do_extract(archive_name, verbose_op);
            break;

        case ACTION_TOC:
            do_toc(archive_name, verbose_op);
            break;

        case ACTION_VALIDATE:
            do_validate(archive_name);
            break;

            // I already did a check for no action so i dont think we will reach here
            // but can't hurt to have a default section
        default:
            exit(NO_ACTION_GIVEN);
    }

    return EXIT_SUCCESS;
}
