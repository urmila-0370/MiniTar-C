#include <stdio.h>
#include <string.h>

#include "file_list.h"
#include "minitar.h"

int main(int argc, char **argv) {
    if (argc < 4) {
        printf("Usage: %s -c|a|t|u|x -f ARCHIVE [FILE...]\n", argv[0]);
        return 0;
    }

    file_list_t files;
    file_list_init(&files);

    char operation = argv[1][1];        // getting char after the '-'
    const char *archive_name = argv[3]; // archive name comes after the "-f"

    // adding files for operations that need them
    if (operation == 'c' || operation == 'a' || operation == 'u') {
        if (argc < 5) {
            printf("Error no files specified\n");
            file_list_clear(&files);
            return 1;
        }
        
        for (int i = 4; i < argc; i++) {
            int result = file_list_add(&files, argv[i]);
            if (result != 0) {
                printf("Error adding file to list\n");
                file_list_clear(&files);
                return 1;
            }
        }
    }

    // Run operations
    if (operation == 'c') {
        int result = create_archive(archive_name, &files);
        if (result != 0) {
            file_list_clear(&files);
            return 1;
        }
    } 
    else if (operation == 'a') {
        int result = append_files_to_archive(archive_name, &files);
        if (result != 0) {
            file_list_clear(&files);
            return 1;
        }
    }
    else if (operation == 't') {
         // what files are in the archive
        file_list_t archive_files;
        file_list_init(&archive_files);
        
        int result = get_archive_file_list(archive_name, &archive_files);
        if (result != 0) {
            file_list_clear(&archive_files);
            file_list_clear(&files);
            return 1;
        }
        
        node_t *current = archive_files.head; //printing file naem
        while (current != NULL) {
            printf("%s\n", current->name);
            current = current->next;
        }
        
        file_list_clear(&archive_files);
    }
    else if (operation == 'u') {

        file_list_t archive_files;
        file_list_init(&archive_files);
        
        int result = get_archive_file_list(archive_name, &archive_files);
        if (result != 0) {
            file_list_clear(&archive_files);
            file_list_clear(&files);
            return 1;
        }
        
        // checking if all the files are actually in the archive
        int subset_check = file_list_is_subset(&files, &archive_files);
        if (subset_check == 0) {
            printf("Error: One or more of the specified files is not already present in archive\n");
            file_list_clear(&archive_files);
            file_list_clear(&files);
            return 1;

        }
        
        result = append_files_to_archive(archive_name, &files);
        if (result != 0) {
            file_list_clear(&archive_files);
            file_list_clear(&files);
            return 1;
        }
        
        file_list_clear(&archive_files);
    }
    else if (operation == 'x') {
        int result = extract_files_from_archive(archive_name);
        if (result != 0) {
            file_list_clear(&files);
            return 1;
    } 
}
    else {
        fprintf(stderr, "Unknown operation: %c\n", operation);
        file_list_clear(&files);
        return 1;
    }

    // cleaning
    file_list_clear(&files);
    return 0;
}