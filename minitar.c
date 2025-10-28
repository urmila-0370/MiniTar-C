#include "minitar.h"

#include <fcntl.h>
#include <grp.h>
#include <math.h>
#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/types.h>
#include <unistd.h>

#define NUM_TRAILING_BLOCKS 2
#define MAX_MSG_LEN 128
#define BLOCK_SIZE 512

// Constants for tar compatibility information
#define MAGIC "ustar"

// Constants to represent different file types
// We'll only use regular files in this project
#define REGTYPE '0'
#define DIRTYPE '5'

/*
 * Helper function to compute the checksum of a tar header block
 * Performs a simple sum over all bytes in the header in accordance with POSIX
 * standard for tar file structure.
 */
void compute_checksum(tar_header *header) {
    // Have to initially set header's checksum to "all blanks"
    memset(header->chksum, ' ', 8);
    unsigned sum = 0;
    char *bytes = (char *) header;
    for (int i = 0; i < sizeof(tar_header); i++) {
        sum += bytes[i];
    }
    snprintf(header->chksum, 8, "%07o", sum);
}

/*
 * Populates a tar header block pointed to by 'header' with metadata about
 * the file identified by 'file_name'.
 * Returns 0 on success or -1 if an error occurs
 */
int fill_tar_header(tar_header *header, const char *file_name) {
    memset(header, 0, sizeof(tar_header));
    char err_msg[MAX_MSG_LEN];
    struct stat stat_buf;
    // stat is a system call to inspect file metadata
    if (stat(file_name, &stat_buf) != 0) {
        snprintf(err_msg, MAX_MSG_LEN, "Failed to stat file %s", file_name);
        perror(err_msg);
        return -1;
    }

    strncpy(header->name, file_name, 100);    
    snprintf(header->mode, 8, "%07o",
             stat_buf.st_mode & 07777);    // Permissions for file, 0-padded octal

    snprintf(header->uid, 8, "%07o", stat_buf.st_uid);    // Owner ID of the file, 0-padded octal
    struct passwd *pwd = getpwuid(stat_buf.st_uid);       
    if (pwd == NULL) {
        snprintf(err_msg, MAX_MSG_LEN, "Failed to look up owner name of file %s", file_name);
        perror(err_msg);
        return -1;
    }
    strncpy(header->uname, pwd->pw_name, 32);    // Owner name of the file, null-terminated string

    snprintf(header->gid, 8, "%07o", stat_buf.st_gid);    // Group ID of the file, 0-padded octal
    struct group *grp = getgrgid(stat_buf.st_gid);        // Look up name corresponding to group ID
    if (grp == NULL) {
        snprintf(err_msg, MAX_MSG_LEN, "Failed to look up group name of file %s", file_name);
        perror(err_msg);
        return -1;
    }
    strncpy(header->gname, grp->gr_name, 32);    // Group name of the file, null-terminated string

    snprintf(header->size, 12, "%011o",
             (unsigned) stat_buf.st_size);    // File size, 0-padded octal
    snprintf(header->mtime, 12, "%011o",
             (unsigned) stat_buf.st_mtime);    // Modification time, 0-padded octal
    header->typeflag = REGTYPE;                // File type, always regular file in this project
    strncpy(header->magic, MAGIC, 6);          // Special, standardized sequence of bytes
    memcpy(header->version, "00", 2);          // A bit weird, sidesteps null termination
    snprintf(header->devmajor, 8, "%07o",
             major(stat_buf.st_dev));    // Major device number, 0-padded octal
    snprintf(header->devminor, 8, "%07o",
             minor(stat_buf.st_dev));    // Minor device number, 0-padded octal

    compute_checksum(header);
    return 0;
}

/*
 * Removes 'nbytes' bytes from the file identified by 'file_name'
 * Returns 0 upon success, -1 upon error
 * Note: This function uses lower-level I/O syscalls (not stdio), which we'll learn about later
 */
int remove_trailing_bytes(const char *file_name, size_t nbytes) {
    char err_msg[MAX_MSG_LEN];

    struct stat stat_buf;
    if (stat(file_name, &stat_buf) != 0) {
        snprintf(err_msg, MAX_MSG_LEN, "Failed to stat file %s", file_name);
        perror(err_msg);
        return -1;
    }

    off_t file_size = stat_buf.st_size;
    if (nbytes > file_size) {
        file_size = 0;
    } else {
        file_size -= nbytes;
    }

    if (truncate(file_name, file_size) != 0) {
        snprintf(err_msg, MAX_MSG_LEN, "Failed to truncate file %s", file_name);
        perror(err_msg);
        return -1;
    }
    return 0;
}

/*   Creates a new archive file, overwriting if it already exists.
 *   Writes headers and contents of all files in the list, then adds
 *   the two block footer at the end.
 */

int create_archive(const char *archive_name, const file_list_t *files) {

    // Open the archive file for writing (overwrite if it exists)
    FILE *archive = fopen(archive_name, "wb");
    if (archive == NULL) {
        perror("could not make archive");
        return -1;
    }
    
    // Go through each file in the list
    node_t *current = files->head;
    while (current != NULL) {
        tar_header header;
        if (fill_tar_header(&header, current->name) != 0) {
            fclose(archive);
            return -1;
        }

        if (fwrite(&header, sizeof(tar_header), 1, archive) != 1) {
                perror("could not write file header");
                fclose(archive);
                return -1;
            }

        // Open the actual file to copy into the archive
        FILE *file = fopen(current->name, "rb");
        if (file == NULL) {
            perror("could not open file");
            fclose(archive);
            return -1;
        }

        int file_size = 0; // getting the file size
        sscanf(header.size, "%o", &file_size);

        // Copying in blocks of 512 bytes
        char block[BLOCK_SIZE];
        int bytes_left = file_size;

        while (bytes_left > 0) {
            memset(block, 0, BLOCK_SIZE);

            size_t bytes_to_read;
            if (bytes_left < BLOCK_SIZE) {
                bytes_to_read = bytes_left;
            } else {
                bytes_to_read = BLOCK_SIZE;
            }

            size_t bytes_read = fread(block, 1, bytes_to_read, file);
            if (bytes_read != bytes_to_read) {
                perror("Error reading from the file");
                fclose(file);
                fclose(archive);
                return -1;
            }

            // Writing the full 512-byte to the archive
            if (fwrite(block, BLOCK_SIZE, 1, archive) != 1) {
                perror("error writing file data to archive");
                fclose(file);
                fclose(archive);
                return -1;
            }

            bytes_left -= bytes_read; //how many bytes are left
        }

        fclose(file);
        current = current->next;
    
    }

    // add 2 empty blocks at end
    char zero[BLOCK_SIZE];
    memset(zero, 0, BLOCK_SIZE);
    for (int i = 0; i < NUM_TRAILING_BLOCKS; i++) {
        fwrite(zero, BLOCK_SIZE, 1, archive);
    }

    fclose(archive);
    return 0;

}

/*   Opens an existing archive, removes the old footer, and appends
 *   new files to the archive with their headers and contents.
 *   And adds a new footer.
 */

int append_files_to_archive(const char *archive_name, const file_list_t *files) {

    FILE *check = fopen(archive_name, "rb");
    if (check == NULL) {
        perror("archive does not exist");
        return -1;
    }
    fclose(check);
    
    // Removing old footer
    if (remove_trailing_bytes(archive_name, NUM_TRAILING_BLOCKS * BLOCK_SIZE) != 0) {
        return -1;
    }

    FILE *archive = fopen(archive_name, "ab"); //appending
    if (archive == NULL) {
        perror("Error opening archive for append");
        return -1;
    }
    

    node_t *current = files->head; //adding each file in the list
    while (current != NULL) {
        tar_header header;
        if (fill_tar_header(&header, current->name) != 0) {
            fclose(archive);
            return -1;
        }
        

        if (fwrite(&header, sizeof(tar_header), 1, archive) != 1) {
            perror("error writing header");
            fclose(archive);
            return -1;
        }
        
        FILE *file = fopen(current->name, "rb");
        if (file == NULL) {
            perror("error opening file");
            fclose(archive);
            return -1;
        }
        
        int file_size;
        sscanf(header.size, "%o", &file_size);
        
        // copying file data in chunks
        char buffer[BLOCK_SIZE];
        int bytes_remaining = file_size;
        
        while (bytes_remaining > 0) {

            memset(buffer, 0, BLOCK_SIZE);

           size_t to_read;
            if (bytes_remaining < BLOCK_SIZE) {
                to_read = bytes_remaining;
            } else {
                to_read = BLOCK_SIZE;
            }
            size_t bytes_read = fread(buffer, 1, to_read, file);
            
            if (bytes_read != to_read) {
                perror("error reading file");
                fclose(file);
                fclose(archive);
                return -1;
            }
            
            // writing block (512 bytes) to archive
            if (fwrite(buffer, BLOCK_SIZE, 1, archive) != 1) {
                perror("error writing to archive");
                fclose(file);
                fclose(archive);
                return -1;
            }
            
            bytes_remaining -= bytes_read;
        }
        
        fclose(file);
        current = current->next;
    }
    
    // adding  a new footer
    char zero_block[BLOCK_SIZE];
    memset(zero_block, 0, BLOCK_SIZE);
    for (int i = 0; i < NUM_TRAILING_BLOCKS; i++) {
        fwrite(zero_block, BLOCK_SIZE, 1, archive);
    }
    
    fclose(archive);
    return 0;
}

/*   Reads through an archive and builds a list of all file names.
 *   Uses fseek to skip over file contents.
 */

int get_archive_file_list(const char *archive_name, file_list_t *files) {

    FILE *archive = fopen(archive_name, "rb");
    if (archive == NULL) {
        perror("cannot open archive");
        return -1;
    }
    
    tar_header header;
    while (fread(&header, sizeof(tar_header), 1, archive) == 1) {
        if (header.name[0] == '\0') {
            break;  // if we hit the footer
        }
        
        if (file_list_add(files, header.name) != 0) {
            fprintf(stderr, "memory allocation failed\n");
            fclose(archive);
            return -1;
        }
        
        int file_size;
        sscanf(header.size, "%o", &file_size);
        
        int num_blocks = (file_size + BLOCK_SIZE - 1) / BLOCK_SIZE;
        
        if (fseek(archive, num_blocks * BLOCK_SIZE, SEEK_CUR) != 0) { // seek past the file contents
            perror("Error seeking in archive"); 
            fclose(archive);
            return -1;
        }
    }
    
    fclose(archive);
    return 0;
}

/*
 *   Extracts files from the archive into the current directory.
 *   Ensures only the most recent version of a file is written if
 *   duplicates are there.
 */
int extract_files_from_archive(const char *archive_name) {

    FILE *archive = fopen(archive_name, "rb");
    if (archive == NULL) {
        perror("error opening archive");
        return -1;
    }
    
    tar_header header;

    file_list_t all_files;
    file_list_init(&all_files);
    
    rewind(archive);  // starting from beginning
    
    while (fread(&header, sizeof(tar_header), 1, archive) == 1) {
        if (header.name[0] == '\0') {
            break;
        }
        
        // adding to our list
        if (file_list_add(&all_files, header.name) != 0) {
            fprintf(stderr, "Memory allocation failed\n");
            fclose(archive);
            file_list_clear(&all_files);
            return -1;
        }
        
        int file_size;
        sscanf(header.size, "%o", &file_size);
        int num_blocks = (file_size + BLOCK_SIZE - 1) / BLOCK_SIZE;
        
        if (fseek(archive, num_blocks * BLOCK_SIZE, SEEK_CUR) != 0) {
            perror("error seeking in archive");
            fclose(archive);
            file_list_clear(&all_files);
            return -1;
        }
    }
    
    //extracting files, but only keeping the last of each
    rewind(archive);
    
    while (fread(&header, sizeof(tar_header), 1, archive) == 1) {
        if (header.name[0] == '\0') {
            break;
        }
        
        int file_size;
        sscanf(header.size, "%o", &file_size);
        int num_blocks = (file_size + BLOCK_SIZE - 1) / BLOCK_SIZE;
        
        int current_pos = ftell(archive);
        int occurrences_after = 0;
        
        tar_header temp_header;
        while (fread(&temp_header, sizeof(tar_header), 1, archive) == 1) {
            if (temp_header.name[0] == '\0') 
            break;
            
            if (strcmp(temp_header.name, header.name) == 0) {
                occurrences_after++;
            }
            
            // Skip this file's content
            int temp_file_size;
            sscanf(temp_header.size, "%o", &temp_file_size);
            int temp_num_blocks = (temp_file_size + BLOCK_SIZE - 1) / BLOCK_SIZE;
            if (fseek(archive, temp_num_blocks * BLOCK_SIZE, SEEK_CUR) != 0) {
                perror("Error seeking in archive");
                fclose(archive);
                file_list_clear(&all_files);
                return -1;
            }
        }
        
        // Restoring position
        if (fseek(archive, current_pos, SEEK_SET) != 0) {
            perror("error seeking in archive");
            fclose(archive);
            file_list_clear(&all_files);
            return -1;
        }
        
        if (occurrences_after == 0) { ///if this is the last occurrence
            FILE *output = fopen(header.name, "wb");
            if (output == NULL) {
                perror("Error creating output file");
                fclose(archive);
                file_list_clear(&all_files);
                return -1;
            }
            
            char buffer[BLOCK_SIZE];
            int bytes_remaining = file_size;
            
            for (int block = 0; block < num_blocks; block++) {
                if (fread(buffer, BLOCK_SIZE, 1, archive) != 1) {
                    perror("error reading from archive");
                    fclose(output);
                    fclose(archive);
                    file_list_clear(&all_files);
                    return -1;
                }
                
                // Writing only file bytes,no padding
                size_t to_write;
                if (bytes_remaining < BLOCK_SIZE) {
                    to_write = bytes_remaining;
                } else {
                    to_write = BLOCK_SIZE;
                }
                if (fwrite(buffer, 1, to_write, output) != to_write) {
                    perror("Error writing to output file");
                    fclose(output);
                    fclose(archive);
                    file_list_clear(&all_files);
                    return -1;
                }
                
                bytes_remaining -= to_write;
            }
            fclose(output);

        } else {
            if (fseek(archive, num_blocks * BLOCK_SIZE, SEEK_CUR) != 0) { //skiping this one as its not last
                perror("Error seeking in archive");
                fclose(archive);
                file_list_clear(&all_files);
                return -1;
            }
        }
    }
    
    fclose(archive);
    file_list_clear(&all_files);
    return 0;
}
