/***************************************************
 * SC MK14, 2026.05. Princz László
 * Based on https://github.com/twostickes/MK14WAVwrite
 *
 * MK-14 tape format
 * bit 0->7
 * 0 : High 4ms  Low 28ms
 * 1 : High 16ms Low 16ms
 * Example: C4 (11000100)
 *        0           0         1           0          0          0         1          1
 *    _          _          ____       _          _          _          ____       ____
 *   | |_______ | |_______ |    |____ | |_______ | |_______ | |_______ |    |____ |    |____
 *    4   28     4    28     16   16   4    28    4    28    4    28     16   16    16   16.
 * Read (LOAD)
 *   Wait for SENSE_B high
 *   Wait 14ms
 *   8 * Read SENSE_B as a next bit
 *   Wait 14ms
 *   store byte, and restart loop
 * Base frequenczy 1.5kHz
 ****************************************************/
#include <sys/types.h>
#include <sys/stat.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdbool.h>
#include "getopt.h"
#include "math.h"

#define VM 0
#define VS 2
#define VB 'b'

#define WAV_SAMPLE_RATE 44100L
#define DEFAULT_CLOCK_FREQ 4433619L
#define HIGH 255
#define LOW 0

unsigned long BASE_FREQU = 1600L;
unsigned long CPU_FREQ_HZ = DEFAULT_CLOCK_FREQ; // 4000000 for VDU;

bool verbose = false;
bool square = false;
bool invert = false;
bool digital = false;
int prepost_ms = 0;

uint8_t get_gap() {
    return LOW + ( HIGH - LOW ) / 2;
}

uint8_t get_silence() {
    if ( digital ) {
        return invert ? HIGH : LOW;
    } else {
        return LOW + ( HIGH - LOW ) / 2;
    }
}

uint8_t get_sample_value( long index, long full ) {
    if ( digital ) {
        return invert ? LOW : HIGH;
    } else {
        double d = HIGH - LOW;
        double alfa = 2 * 3.1415926 * index / full;
        double value = d / 2 * sin( alfa );
        uint8_t v = 0;
        if ( square ) {
            v = ( value < 0 ) ? LOW : HIGH;
        } else {
            v = get_silence() + value;
        }
        return invert ? 255 - v : v;
    }
}

unsigned long ms2sample_counter( unsigned long ms ) { // 
//    return WAV_SAMPLE_RATE * ms / 1000;
    return WAV_SAMPLE_RATE * ms / 1000L * DEFAULT_CLOCK_FREQ / CPU_FREQ_HZ;
}

void write_high_ms( FILE *fout, unsigned long ms ) {
    unsigned long sample_counter = ms2sample_counter( ms );
    // wave_length_s = 1 / BASE_FREQU
    // sample_time = 1 / WAV_SAMPLE_RATE
    // wave_sample_counter = wave_length_s / sample_time
    unsigned long wave_sample_counter = WAV_SAMPLE_RATE / BASE_FREQU;
    for( unsigned long i = 0; i < sample_counter; i++ ) {
        uint8_t value = get_sample_value( i%wave_sample_counter, wave_sample_counter );
        fputc( value, fout );
    }
}

void write_silence_ms( FILE *fout, unsigned long ms ) {
    unsigned long sample_counter = ms2sample_counter( ms );
    for( int i = 0; i < sample_counter; i++ ) {
        fputc( get_silence(), fout );
    }
}

void write_gap_ms( FILE *fout, unsigned long ms ) {
    unsigned long sample_counter = ms2sample_counter( ms );
    for( int i = 0; i < sample_counter; i++ ) {
        fputc( get_gap(), fout );
    }
}

void write_bit( FILE* fout, int bit ) {
    int high_ms = bit ? 16 : 4;
    write_high_ms( fout, high_ms );
    write_silence_ms( fout, 32 - high_ms );
}

void write_byte( FILE *fout, unsigned char b ) {
    for( int i=0; i<8; i++ ) {
        write_bit( fout, b & 1<<i );
    }
}

unsigned long copy_data( FILE *fin, FILE *fout ) {
    unsigned long cnt = 0;
    for( unsigned char c = fgetc( fin ); !feof( fin ); c = fgetc( fin ) ) {
        write_byte( fout, c );
        cnt++;
    }
    return cnt;
}

void write_leading( FILE *fout, int counter ) {
    for( int i=0; i<counter; i++ ) {
        write_bit( fout, 1 );
    }
}

void convert( FILE *fin, FILE *fout ) { // return sample counter
    write_gap_ms( fout, prepost_ms );
    unsigned long data_size = copy_data( fin, fout );
    write_gap_ms( fout, prepost_ms );
}

/**
 * Wav header size
 */
void wavheaderout( FILE *f, int numsamp ) {
    fprintf( f, "%s", "RIFF" );         //     Chunk ID - konstans, 4 byte hosszú, értéke 0x52494646, ASCII kódban "RIFF"
    int totlen = 44 + numsamp;
    fputc( (totlen & 0xff), f );  //     Chunk Size - 4 byte hosszú, a fájlméretet tartalmazza bájtokban a fejléccel együtt, értéke 0x01D61A72 (decimálisan 30808690, vag
    fputc( (totlen >> 8) & 0xff, f );
    fputc( (totlen >> 16) & 0xff, f );
    fputc( (totlen >> 24) & 0xff, f );
    int srate = WAV_SAMPLE_RATE;
    fprintf( f, "%s", "WAVE" );         //     Format - konstans, 4 byte hosszú,értéke 0x57415645, ASCII kódban "WAVE"
    fprintf( f, "%s", "fmt " );         //     SubChunk1 ID - konstans, 4 byte hosszú, értéke 0x666D7420, ASCII kódban "fmt "
    fprintf( f, "%c%c%c%c", 0x10, 0, 0, 0 );  //     SubChunk1 Size - 4 byte hosszú, a fejléc méretét tartalmazza, esetünkben 0x00000010
    fprintf( f, "%c%c", 0x1, 0x0 );     //     Audio Format - 2 byte hosszú, PCM esetében 0x0001
    fprintf( f, "%c%c", 0x1, 0x0 );     //     Num Channels - 2 byte hosszú, csatornák számát tartalmazza, esetünkben 0x0002
    fprintf( f, "%c%c%c%c",srate&255, srate>>8, 0, 0 ); //     Sample Rate - 4 byte hosszú, mintavételezési frekvenciát tartalmazza, esetünkben 0x00007D00 (decimálisan 32000)
    fprintf( f, "%c%c%c%c",srate&255, srate>>8, 0, 0 ); //     Byte Rate - 4 byte hosszú, értéke 0x0000FA00 (decmálisan 64000)
    fprintf( f, "%c%c", 0x01, 0 ); //	Bytes Per Sample: 1=8 bit Mono, 2=8 bit Stereo or 16 bit Mono, 4=16 bit Stereo
    fprintf( f, "%c%c", 0x08, 0 ); //	//     Bits Per Sample - 2 byte hosszú, felbontást tartalmazza bitekben, értéke 0x0008
    fprintf( f, "%s", "data");     //     Sub Chunk2 ID - konstans, 4 byte hosszú, értéke 0x64617461, ASCII kódban "data"
    fprintf( f, "%c%c%c%c", numsamp &0xff, (numsamp >>8)&0xff, (numsamp >>16)&0xff, (numsamp >>24)&0xff ); //	Length Of Data To Follow : Sub Chunk2 Size - 4 byte hosszú, az adatblokk méretét tartalmazza bájtokban, értéke 0x01D61A1E
}

void print_usage() {
    printf( "mk14bin2wav v%d.%d%c (build: %s)\n", VM, VS, VB, __DATE__ );
    printf( "Convert binary data to MK-14 (TeleType) wav format.\n");
    printf( "Copyright 2026 by László Princz\n");
    printf( "Usage:\n");
    printf( "mk14bin2wav <input_filename> [<output_filename_without_wav_extension>]\n" );
    printf( "Convert binary file to %d sampled 8 bit mono wav format.\n", WAV_SAMPLE_RATE );
    printf( "Command line option:\n");
    printf( "-v          : set verbose mode\n" );
    printf( "-s          : square base wave instead of sine wave\n" );
    printf( "-d          : digital signal instead of wave\n" );
    printf( "-i          : invert wav\n" );
    printf( "-b n        : base frequency. Default value is %dHz\n", BASE_FREQU );
    printf( "-c n        : mk14 coclk frequency. Default value is %dHz\n", CPU_FREQ_HZ );
    printf( "-p ms       : prefix and postfix silence in ms. Default value is %dms\n", prepost_ms );
    printf( "-h          : prints this text\n");
    exit(1);
}

int main(int argc, char *argv[]) {
    bool finished = false;
    int argd = argc;

    while ( !finished ) {
        switch ( getopt ( argc, argv, "?hvsidp:c:b:" ) ) {
            case -1:
            case ':':
                finished = true;
                break;
            case '?':
            case 'h':
                print_usage();
                break;
            case 'c' :
                if ( !sscanf( optarg, "%i", &BASE_FREQU ) ) {
                    fprintf( stderr, "Error parsing argument for '-c'.\n");
                    exit(2);
                }
                break;
            case 'b' :
                if ( !sscanf( optarg, "%i", &BASE_FREQU ) ) {
                    fprintf( stderr, "Error parsing argument for '-b'.\n");
                    exit(2);
                }
                break;
            case 'p' :
                if ( !sscanf( optarg, "%i", &prepost_ms ) ) {
                    fprintf( stderr, "Error parsing argument for '-p'.\n");
                    exit(2);
                }
                break;
            case 'v':
                verbose = true;
                break;
            case 's':
                square = true;
                break;
            case 'd':
                digital = true;
                break;
            case 'i':
                invert = true;
                break;
            default:
                break;
        }
    }

    if ( argc - optind > 0 ) {
        char inname[ 80 ]; // Input filename
        char outname[ 80 ]; // Output filename
        FILE *fin,*fout;
        strcpy( inname, argv[ optind ] );
        strcpy( outname, inname ); // The default output name is input filename + .wav
        if ( argc - optind > 1 ) strcpy( outname, argv[ optind + 1 ] );
        if ( argc - optind > 2 ) print_usage();
        strcat( outname, ".wav" );
        if ( fin = fopen( inname, "rb" ) ) {
            if ( fout = fopen( outname, "wb" ) ) {
                fprintf( stdout, "Start conversion from '%s' to '%s'\n", inname, outname );
                wavheaderout( fout, 0 );
                convert( fin, fout );
                unsigned long sample_counter = ftell( fout ) - 44;
                fseek( fout, 0, SEEK_SET );
                wavheaderout( fout, sample_counter );
                fclose( fout );
                fclose( fin );
            } else {
                fprintf( stderr, "Error creating %s.\n", outname );
                exit(4);
            }
        } else {
            fprintf( stderr, "Error opening %s.\n", inname );
            exit(4);
        }
    } else {
        print_usage();
    }
}
