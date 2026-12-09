#pragma once

#define ED_NS ed
#define ED_NAMESPACE_OPEN_SCOPE namespace ED_NS {
#define ED_NAMESPACE_CLOSE_SCOPE }

#define ED_NOTICE_NS
#define ED_NOTICE_NAMESPACE_OPEN_SCOPE namespace ednotice {
#define ED_NOTICE_NAMESPACE_CLOSE_SCOPE }

#define ED_DISABLE_COPY_AND_ASSIGN(ClassType)                                  \
  ClassType(const ClassType &) = delete;                                       \
  ClassType &operator=(const ClassType &) = delete
