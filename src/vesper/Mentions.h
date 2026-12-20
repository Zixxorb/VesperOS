#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): mentions. The phone app
// writes a mention as "@[name]"; the banners, the previews, the conversations and the message
// history's list show it as "@name".

#include <stddef.h>

namespace vesper {

// in, copied to out (at most n - 1 characters, always ended), each "@[name]" (a name: up to 32
// characters) as "@name"; anything else as it is
void plainMentions(char* out, size_t n, const char* in);

}  // namespace vesper
