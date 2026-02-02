// SPDX-License-Identifier: Unlicense
#ifndef AV_PLUS_PLUS_EXPORT_H
#define AV_PLUS_PLUS_EXPORT_H

#include <QtGlobal>

#ifdef AVPP_API
# define AVPP_PUBLIC Q_DECL_EXPORT
#else
# define AVPP_PUBLIC Q_DECL_IMPORT
#endif

#endif // AV_PLUS_PLUS_EXPORT_H
