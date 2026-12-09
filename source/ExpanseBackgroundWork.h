#pragma once
#if defined(_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif
#if defined(__SSE__) || defined(_M_X64)
 #include <xmmintrin.h>
#endif

namespace expansefx::reverb
{
// Only for our private std::thread workers, never the host's audio thread.
// Flush tiny subnormal tails exactly as the audio callback does on x64.
class BackgroundWorkScope
{
public:
    BackgroundWorkScope() noexcept
    {
#if defined(_WIN32)
        (void) ::SetThreadPriority(::GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
#if defined(__SSE__) || defined(_M_X64)
        savedMxcsr = _mm_getcsr();
        _mm_setcsr(savedMxcsr | 0x8040u);
#endif
    }
    ~BackgroundWorkScope() noexcept
    {
#if defined(__SSE__) || defined(_M_X64)
        _mm_setcsr(savedMxcsr);
#endif
    }
    BackgroundWorkScope(const BackgroundWorkScope&) = delete;
    BackgroundWorkScope& operator=(const BackgroundWorkScope&) = delete;
private:
#if defined(__SSE__) || defined(_M_X64)
    unsigned int savedMxcsr = 0;
#endif
};
}
