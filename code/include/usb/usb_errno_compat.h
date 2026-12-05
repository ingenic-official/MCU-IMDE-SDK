#ifndef USB_ERRNO_COMPAT_H
#define USB_ERRNO_COMPAT_H

#ifndef EPERM
#define EPERM 1
#elif EPERM != 1
#error "USB errno mismatch: EPERM"
#endif
#ifndef ENOENT
#define ENOENT 2
#elif ENOENT != 2
#error "USB errno mismatch: ENOENT"
#endif
#ifndef ESRCH
#define ESRCH 3
#elif ESRCH != 3
#error "USB errno mismatch: ESRCH"
#endif
#ifndef EINTR
#define EINTR 4
#elif EINTR != 4
#error "USB errno mismatch: EINTR"
#endif
#ifndef EIO
#define EIO 5
#elif EIO != 5
#error "USB errno mismatch: EIO"
#endif
#ifndef ENXIO
#define ENXIO 6
#elif ENXIO != 6
#error "USB errno mismatch: ENXIO"
#endif
#ifndef EAGAIN
#define EAGAIN 11
#elif EAGAIN != 11
#error "USB errno mismatch: EAGAIN"
#endif
#ifndef ENOMEM
#define ENOMEM 12
#elif ENOMEM != 12
#error "USB errno mismatch: ENOMEM"
#endif
#ifndef EACCES
#define EACCES 13
#elif EACCES != 13
#error "USB errno mismatch: EACCES"
#endif
#ifndef EBUSY
#define EBUSY 16
#elif EBUSY != 16
#error "USB errno mismatch: EBUSY"
#endif
#ifndef EXDEV
#define EXDEV 18
#elif EXDEV != 18
#error "USB errno mismatch: EXDEV"
#endif
#ifndef ENODEV
#define ENODEV 19
#elif ENODEV != 19
#error "USB errno mismatch: ENODEV"
#endif
#ifndef EISDIR
#define EISDIR 21
#elif EISDIR != 21
#error "USB errno mismatch: EISDIR"
#endif
#ifndef EINVAL
#define EINVAL 22
#elif EINVAL != 22
#error "USB errno mismatch: EINVAL"
#endif
#ifndef EPIPE
#define EPIPE 32
#elif EPIPE != 32
#error "USB errno mismatch: EPIPE"
#endif
#ifndef EDOM
#define EDOM 33
#elif EDOM != 33
#error "USB errno mismatch: EDOM"
#endif
#ifndef ERANGE
#define ERANGE 34
#elif ERANGE != 34
#error "USB errno mismatch: ERANGE"
#endif
#ifndef EIDRM
#define EIDRM 36
#elif EIDRM != 36
#error "USB errno mismatch: EIDRM"
#endif
#ifndef ENODATA
#define ENODATA 61
#elif ENODATA != 61
#error "USB errno mismatch: ENODATA"
#endif
#ifndef ENOSR
#define ENOSR 63
#elif ENOSR != 63
#error "USB errno mismatch: ENOSR"
#endif
#ifndef EREMOTE
#define EREMOTE 66
#elif EREMOTE != 66
#error "USB errno mismatch: EREMOTE"
#endif
#ifndef ENOLINK
#define ENOLINK 67
#elif ENOLINK != 67
#error "USB errno mismatch: ENOLINK"
#endif
#ifndef ECOMM
#define ECOMM 70
#elif ECOMM != 70
#error "USB errno mismatch: ECOMM"
#endif
#ifndef EPROTO
#define EPROTO 71
#elif EPROTO != 71
#error "USB errno mismatch: EPROTO"
#endif
#ifndef EOPNOTSUPP
#define EOPNOTSUPP 95
#elif EOPNOTSUPP != 95
#error "USB errno mismatch: EOPNOTSUPP"
#endif
#ifndef ECONNRESET
#define ECONNRESET 104
#elif ECONNRESET != 104
#error "USB errno mismatch: ECONNRESET"
#endif
#ifndef ESHUTDOWN
#define ESHUTDOWN 110
#elif ESHUTDOWN != 110
#error "USB errno mismatch: ESHUTDOWN"
#endif
#ifndef ECONNABORTED
#define ECONNABORTED 113
#elif ECONNABORTED != 113
#error "USB errno mismatch: ECONNABORTED"
#endif
#ifndef ETIMEDOUT
#define ETIMEDOUT 116
#elif ETIMEDOUT != 116
#error "USB errno mismatch: ETIMEDOUT"
#endif
#ifndef EHOSTDOWN
#define EHOSTDOWN 117
#elif EHOSTDOWN != 117
#error "USB errno mismatch: EHOSTDOWN"
#endif
#ifndef EHOSTUNREACH
#define EHOSTUNREACH 118
#elif EHOSTUNREACH != 118
#error "USB errno mismatch: EHOSTUNREACH"
#endif
#ifndef EINPROGRESS
#define EINPROGRESS 119
#elif EINPROGRESS != 119
#error "USB errno mismatch: EINPROGRESS"
#endif
#ifndef EMSGSIZE
#define EMSGSIZE 122
#elif EMSGSIZE != 122
#error "USB errno mismatch: EMSGSIZE"
#endif
#ifndef ENOTCONN
#define ENOTCONN 128
#elif ENOTCONN != 128
#error "USB errno mismatch: ENOTCONN"
#endif
#ifndef EOVERFLOW
#define EOVERFLOW 139
#elif EOVERFLOW != 139
#error "USB errno mismatch: EOVERFLOW"
#endif

/* Complete USB error-code table, kept independent of a C library errno.h. */
#ifndef EOK
#define EOK 0
#endif
#ifndef E2BIG
#define E2BIG 7
#endif
#ifndef ENOEXEC
#define ENOEXEC 8
#endif
#ifndef EBADF
#define EBADF 9
#endif
#ifndef ECHILD
#define ECHILD 10
#endif
#ifndef EFAULT
#define EFAULT 14
#endif
#ifndef ENOTBLK
#define ENOTBLK 15
#endif
#ifndef EEXIST
#define EEXIST 17
#endif
#ifndef ENOTDIR
#define ENOTDIR 20
#endif
#ifndef ENFILE
#define ENFILE 23
#endif
#ifndef EMFILE
#define EMFILE 24
#endif
#ifndef ENOTTY
#define ENOTTY 25
#endif
#ifndef ETXTBSY
#define ETXTBSY 26
#endif
#ifndef EFBIG
#define EFBIG 27
#endif
#ifndef ENOSPC
#define ENOSPC 28
#endif
#ifndef ESPIPE
#define ESPIPE 29
#endif
#ifndef EROFS
#define EROFS 30
#endif
#ifndef EMLINK
#define EMLINK 31
#endif
#ifndef ENOMSG
#define ENOMSG 35
#endif
#ifndef ECHRNG
#define ECHRNG 37
#endif
#ifndef EL2NSYNC
#define EL2NSYNC 38
#endif
#ifndef EL3HLT
#define EL3HLT 39
#endif
#ifndef EL3RST
#define EL3RST 40
#endif
#ifndef ELNRNG
#define ELNRNG 41
#endif
#ifndef EUNATCH
#define EUNATCH 42
#endif
#ifndef ENOCSI
#define ENOCSI 43
#endif
#ifndef EL2HLT
#define EL2HLT 44
#endif
#ifndef EDEADLK
#define EDEADLK 45
#endif
#ifndef ENOLCK
#define ENOLCK 46
#endif
#ifndef EBADE
#define EBADE 50
#endif
#ifndef EBADR
#define EBADR 51
#endif
#ifndef EXFULL
#define EXFULL 52
#endif
#ifndef ENOANO
#define ENOANO 53
#endif
#ifndef EBADRQC
#define EBADRQC 54
#endif
#ifndef EBADSLT
#define EBADSLT 55
#endif
#ifndef EDEADLOCK
#define EDEADLOCK 56
#endif
#ifndef EBFONT
#define EBFONT 57
#endif
#ifndef ENOSTR
#define ENOSTR 60
#endif
#ifndef ETIME
#define ETIME 62
#endif
#ifndef ENONET
#define ENONET 64
#endif
#ifndef ENOPKG
#define ENOPKG 65
#endif
#ifndef EADV
#define EADV 68
#endif
#ifndef ESRMNT
#define ESRMNT 69
#endif
#ifndef EMULTIHOP
#define EMULTIHOP 74
#endif
#ifndef ELBIN
#define ELBIN 75
#endif
#ifndef EDOTDOT
#define EDOTDOT 76
#endif
#ifndef EBADMSG
#define EBADMSG 77
#endif
#ifndef EFTYPE
#define EFTYPE 79
#endif
#ifndef ENOTUNIQ
#define ENOTUNIQ 80
#endif
#ifndef EBADFD
#define EBADFD 81
#endif
#ifndef EREMCHG
#define EREMCHG 82
#endif
#ifndef ELIBACC
#define ELIBACC 83
#endif
#ifndef ELIBBAD
#define ELIBBAD 84
#endif
#ifndef ELIBSCN
#define ELIBSCN 85
#endif
#ifndef ELIBMAX
#define ELIBMAX 86
#endif
#ifndef ELIBEXEC
#define ELIBEXEC 87
#endif
#ifndef ENOSYS
#define ENOSYS 88
#endif
#ifndef ENMFILE
#define ENMFILE 89
#endif
#ifndef ENOTEMPTY
#define ENOTEMPTY 90
#endif
#ifndef ENAMETOOLONG
#define ENAMETOOLONG 91
#endif
#ifndef ELOOP
#define ELOOP 92
#endif
#ifndef EPFNOSUPPORT
#define EPFNOSUPPORT 96
#endif
#ifndef ENOBUFS
#define ENOBUFS 105
#endif
#ifndef EAFNOSUPPORT
#define EAFNOSUPPORT 106
#endif
#ifndef EPROTOTYPE
#define EPROTOTYPE 107
#endif
#ifndef ENOTSOCK
#define ENOTSOCK 108
#endif
#ifndef ENOPROTOOPT
#define ENOPROTOOPT 109
#endif
#ifndef ECONNREFUSED
#define ECONNREFUSED 111
#endif
#ifndef EADDRINUSE
#define EADDRINUSE 112
#endif
#ifndef ENETUNREACH
#define ENETUNREACH 114
#endif
#ifndef ENETDOWN
#define ENETDOWN 115
#endif
#ifndef EALREADY
#define EALREADY 120
#endif
#ifndef EDESTADDRREQ
#define EDESTADDRREQ 121
#endif
#ifndef EPROTONOSUPPORT
#define EPROTONOSUPPORT 123
#endif
#ifndef ESOCKTNOSUPPORT
#define ESOCKTNOSUPPORT 124
#endif
#ifndef EADDRNOTAVAIL
#define EADDRNOTAVAIL 125
#endif
#ifndef ENETRESET
#define ENETRESET 126
#endif
#ifndef EISCONN
#define EISCONN 127
#endif
#ifndef ETOOMANYREFS
#define ETOOMANYREFS 129
#endif
#ifndef EPROCLIM
#define EPROCLIM 130
#endif
#ifndef EUSERS
#define EUSERS 131
#endif
#ifndef EDQUOT
#define EDQUOT 132
#endif
#ifndef ESTALE
#define ESTALE 133
#endif
#ifndef ENOTSUP
#define ENOTSUP 134
#endif
#ifndef ENOMEDIUM
#define ENOMEDIUM 135
#endif
#ifndef ENOSHARE
#define ENOSHARE 136
#endif
#ifndef ECASECLASH
#define ECASECLASH 137
#endif
#ifndef EILSEQ
#define EILSEQ 138
#endif
#ifndef ECANCELED
#define ECANCELED 140
#endif
#ifndef ENOTRECOVERABLE
#define ENOTRECOVERABLE 141
#endif
#ifndef EOWNERDEAD
#define EOWNERDEAD 142
#endif
#ifndef ESTRPIPE
#define ESTRPIPE 143
#endif
#ifndef EWOULDBLOCK
#define EWOULDBLOCK EAGAIN
#endif
#ifndef __ELASTERROR
#define __ELASTERROR 2000
#endif

#endif
