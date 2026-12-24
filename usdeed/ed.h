#pragma once

#define ED_NS ed
#define ED_NAMESPACE_OPEN_SCOPE namespace ED_NS {
#define ED_NAMESPACE_CLOSE_SCOPE }

#define ED_NOTICE_NS
#define ED_NOTICE_NAMESPACE_OPEN_SCOPE namespace ednotice {
#define ED_NOTICE_NAMESPACE_CLOSE_SCOPE }

// NOLINTBEGIN(bugprone-macro-parentheses): a type name in parentheses does not
// compile.
#define ED_DISABLE_COPY_AND_ASSIGN(ClassType)                                  \
  ClassType(const ClassType &) = delete;                                       \
  auto operator=(const ClassType &)->ClassType & = delete
// NOLINTEND(bugprone-macro-parentheses)
