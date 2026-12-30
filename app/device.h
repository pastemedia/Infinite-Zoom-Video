#pragma once
namespace oz {
struct Output;
using Mix = void (*)(void *, float *, unsigned);
Output *openOutput(void *user, Mix mix, bool test);
void closeOutput(Output *out);
} // namespace oz
