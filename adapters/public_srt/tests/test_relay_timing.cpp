#include "impairing_relay.hpp"

#include <iostream>

int main()
{
    using namespace std::chrono_literals;
    using namespace robotweax_srt_telemetry_lab;

    const auto read_at = Clock::time_point{} + 1s;
    const auto previous = read_at - 100ms;
    const auto release = [&](Clock::duration age) { return arrival_time(read_at, age, previous) + 10ms; };

    if (release(7ms) != read_at + 3ms || release(40ms) != read_at - 30ms)
    {
        std::cerr << "Socket wait must count toward propagation, including overdue packets\n";
        return 1;
    }
    if (release(0ms) != read_at + 10ms || release(-1ms) != read_at + 10ms)
    {
        std::cerr << "Missing or future timestamp must use the read time\n";
        return 1;
    }
    if (arrival_time(read_at + 1ms, 8ms, read_at) != read_at)
    {
        std::cerr << "A stale timestamp must not overtake a packet with no timestamp\n";
        return 1;
    }
    return 0;
}
