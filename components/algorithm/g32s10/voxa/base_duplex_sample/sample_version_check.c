#include "sample_version_check.h"

#include <stdint.h>
#include <stdio.h>

#include "version.h"

int check_version(void) {
  uint32_t include_version = (uint32_t)VOXA_SDK_VERSION_NUM;
  uint32_t lib_version = voxa_get_version();

  if (include_version != lib_version) {
    fprintf(stderr,
            "voxa version mismatch: include=%#010x lib=%#010x\n",
            (unsigned int)include_version, (unsigned int)lib_version);
    return -1;
  }
  return 0;
}
