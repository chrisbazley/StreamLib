/*
 * StreamLib test: Reader/Writer interoperability
 * Copyright (C) 2026 Christopher Bazley
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 */

#undef NDEBUG

/* ISO library headers */
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* StreamLib headers */
#include "ReaderGKey.h"
#include "ReaderMem.h"
#include "WriterGKey.h"
#include "WriterMem.h"
#include "WriterNull.h"
#ifndef STREAMLIB_NO_STDIO
#include "ReaderRaw.h"
#include "WriterRaw.h"
#endif
#ifdef ACORN_FLEX
#include "ReaderFlex.h"
#include "WriterFlex.h"
#endif

/* Local headers */
#include "Tests.h"

enum {
#ifdef STREAMLIB_NO_STDIO
  MaxHistoryLog2 = 11,
#else
  MaxHistoryLog2 = 12,
#endif
  RandomSeed = 0x5eed,
#if SIZE_MAX < 65536UL
  /* Leave room for the stream state and buffers on a 16-bit target. */
  DataSize = 1024,
  MaxChunkSize = 64
#else
  DataSize = 65536,
  MaxChunkSize = 1024
#endif
};

/* Exercise any compatible pair of initialized streams. Destroying the writer
 before reading is important because some writers buffer their output. */
typedef void InitReaderFn(Reader *reader, void *stream, unsigned int history_log2);

static void test_random_data(Writer *const writer,
                             InitReaderFn *const init_reader,
                             void *const stream,
                             const unsigned int history_log2)
{
  size_t chunk_size = 0;

  srand(RandomSeed);

  for (size_t done = 0; done < DataSize; done += chunk_size) {
    chunk_size = 1 + (size_t)rand() % MaxChunkSize;
    if (chunk_size > DataSize - done) {
      chunk_size = DataSize - done;
    }

    unsigned char expected[MaxChunkSize];

    for (size_t i = 0; i < chunk_size; ++i) {
      expected[i] = (unsigned char)(rand() & UCHAR_MAX);
    }

    assert(writer_fwrite(expected, 1, chunk_size, writer) == chunk_size);
  }
  assert(!writer_ferror(writer));
  assert(writer_destroy(writer) == DataSize);

  Reader reader;
  init_reader(&reader, stream, history_log2);

  srand(RandomSeed);
  
  for (size_t done = 0; done < DataSize; done += chunk_size) {
    chunk_size = 1 + (size_t)rand() % MaxChunkSize;
    if (chunk_size > DataSize - done) {
      chunk_size = DataSize - done;
    }

    unsigned char actual[MaxChunkSize];

    assert(reader_fread(actual, 1, chunk_size, &reader) == chunk_size);
    for (size_t i = 0; i < chunk_size; ++i) {
      assert(actual[i] == (unsigned char)(rand() & UCHAR_MAX));
    }
  }

  assert(!reader_ferror(&reader));
  assert(reader_fgetc(&reader) == EOF);
  assert(reader_feof(&reader));
  reader_destroy(&reader);
}

#ifndef STREAMLIB_NO_STDIO
static void init_raw_reader(Reader *const reader, void *const stream,
                            const unsigned int history_log2)
{
  NOT_USED(history_log2);
  FILE *const file = stream;
  assert(!fseek(file, 0, SEEK_SET));
  reader_raw_init(reader, file);
}

static void init_gkey_reader(Reader *const reader, void *const stream,
                             const unsigned int history_log2)
{
  FILE *const file = stream;
  assert(!fseek(file, 0, SEEK_SET));
  assert(reader_gkey_init(reader, history_log2, file));
}

static void test_raw(void)
{
  Writer writer;
  _Optional FILE *const file = tmpfile();
  assert(file != NULL);

  writer_raw_init(&writer, &*file);
  test_random_data(&writer, init_raw_reader, &*file, 0);

  assert(!fclose(&*file));
}

static void test_gkey(void)
{
  for (unsigned int history_log2 = 0; history_log2 < MaxHistoryLog2; ++history_log2)
  {
    _Optional FILE *const file = tmpfile();
    assert(file != NULL);

    Writer writer;
    assert(writer_gkey_init(&writer, history_log2, 0, &*file));
    test_random_data(&writer, init_gkey_reader, &*file, history_log2);

    assert(!fclose(&*file));
  }
}
#else /* STREAMLIB_NO_STDIO */
typedef struct {
  unsigned char *buffer;
  Writer sink;
  Reader source;
} GKeyMemoryStream;

static void init_gkey_reader(Reader *const reader, void *const stream,
                             const unsigned int history_log2)
{
  GKeyMemoryStream *const memory = stream;
  long const length = writer_destroy(&memory->sink);
  assert(length > 0);
  assert((unsigned long)length <= SIZE_MAX);
  assert(reader_mem_init(&memory->source, memory->buffer, (size_t)length));
  assert(reader_gkey_init_from(reader, history_log2, &memory->source));
}

static void test_gkey(void)
{
  /* The same round trip, using a memory-backed stream instead of tmpfile(). */
  enum { CompressedCapacity = 2 * DataSize + 16 };
  _Optional unsigned char *const buffer = malloc(CompressedCapacity);
  assert(buffer != NULL);
  GKeyMemoryStream memory;
  memory.buffer = &*buffer;

  for (unsigned int history_log2 = 0; history_log2 < MaxHistoryLog2; ++history_log2) {
    Writer writer;
    assert(writer_mem_init(&memory.sink, memory.buffer, CompressedCapacity));
    assert(writer_gkey_init_from(&writer, history_log2, 0, &memory.sink));
    test_random_data(&writer, init_gkey_reader, &memory, history_log2);
    reader_destroy(&memory.source);
  }

  free(buffer);
}
#endif /* STREAMLIB_NO_STDIO */

static void init_mem_reader(Reader *const reader, void *const stream,
                            const unsigned int history_log2)
{
  NOT_USED(history_log2);
  assert(reader_mem_init(reader, stream, DataSize));
}

static void test_mem(void)
{
  Writer writer;
  _Optional unsigned char *const buffer = malloc(DataSize);
  assert(buffer != NULL);

  assert(writer_mem_init(&writer, &*buffer, DataSize));
  test_random_data(&writer, init_mem_reader, &*buffer, 0);

  free(buffer);
}

#ifdef ACORN_FLEX
static void init_flex_reader(Reader *const reader, void *const stream,
                             const unsigned int history_log2)
{
  NOT_USED(history_log2);
  reader_flex_init(reader, stream);
}

static void test_flex(void)
{
  Writer writer;
  void *anchor = FLEX_NULL;

  assert(flex_alloc(&anchor, 0));
  writer_flex_init(&writer, &anchor);
  test_random_data(&writer, init_flex_reader, &anchor, 0);

  flex_free(&anchor);
}
#endif

/* A data source that does not require a real file of LONG_MAX bytes. */
static size_t read_byte(void *ptr, size_t const size, Reader *const reader)
{
  NOT_USED(reader);
  assert(size == 1);
  *(unsigned char *)ptr = 1;
  return size;
}

static void term_reader(Reader *const reader)
{
  NOT_USED(reader);
}

static void test_reader_position_limit(void)
{
  static ReaderFns const fns = {read_byte, term_reader};
  Reader reader;
  unsigned char buf[2] = {0};

  reader_internal_init(&reader, &fns, &reader);
  assert(!reader_fseek(&reader, LONG_MAX - 1, SEEK_SET));
  assert(reader_fread(buf, 1, 1, &reader) == 1);
  assert(reader_ftell(&reader) == LONG_MAX);
  assert(!reader_ferror(&reader));
  assert(buf[0] == 1);

  buf[0] = 0;
  assert(reader_fread(buf, 1, 1, &reader) == 0);
  assert(reader_ferror(&reader));
  assert(reader_ftell(&reader) == LONG_MAX);
  assert(buf[0] == 0);
  reader_destroy(&reader);

  reader_internal_init(&reader, &fns, &reader);
  assert(!reader_fseek(&reader, LONG_MAX - 1, SEEK_SET));
  assert(reader_fread(buf, 1, 2, &reader) == 0);
  assert(reader_ferror(&reader));
  assert(reader_ftell(&reader) == LONG_MAX - 1);
  assert(buf[0] == 0);
  reader_destroy(&reader);
}

static void test_writer_position_limit(void)
{
  Writer writer;
  unsigned char const buf[2] = {0};

  writer_null_init(&writer);
  assert(!writer_fseek(&writer, LONG_MAX - 1, SEEK_SET));
  assert(writer_fwrite(buf, 1, 1, &writer) == 1);
  assert(writer_ftell(&writer) == LONG_MAX);
  assert(!writer_ferror(&writer));

  assert(writer_fwrite(buf, 1, 1, &writer) == 0);
  assert(writer_ferror(&writer));
  assert(writer_ftell(&writer) == LONG_MAX);
  assert(writer_destroy(&writer) == -1);

  writer_null_init(&writer);
  assert(!writer_fseek(&writer, LONG_MAX - 1, SEEK_SET));
  assert(writer_fwrite(buf, 1, 2, &writer) == 0);
  assert(writer_ferror(&writer));
  assert(writer_ftell(&writer) == LONG_MAX - 1);
  assert(writer_destroy(&writer) == -1);
}

void ReaderWriter_tests(void)
{
  static const struct {
    const char *test_name;
    void (*test_func)(void);
  } tests[] = {
#ifndef STREAMLIB_NO_STDIO
    {"Write raw and read back", test_raw},
#endif
    {"Write compressed and read back", test_gkey},
    {"Write to memory and read back", test_mem},
    {"Reader file position limit", test_reader_position_limit},
    {"Writer file position limit", test_writer_position_limit},
#ifdef ACORN_FLEX
    {"Write to Flex and read back", test_flex},
#endif
  };

  for (size_t i = 0; i < ARRAY_SIZE(tests); ++i) {
    printf("Test %zu/", 1 + i);
    printf("%zu : ", ARRAY_SIZE(tests));
    puts(tests[i].test_name);

    Fortify_EnterScope();
    tests[i].test_func();
    Fortify_LeaveScope();
  }
}

