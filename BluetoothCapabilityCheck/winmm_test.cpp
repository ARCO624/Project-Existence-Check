
#include <windows.h>
#include <mmsystem.h>
#include <iostream>
#include <thread>
#include <chrono>
#include <iomanip>

#pragma comment(lib, "winmm.lib")

int main()
{
    UINT selected = 1;

    std::cout << "Reading joystick ID 1...\n";
    std::cout << "Move each controller input separately.\n";
    std::cout << "Press Ctrl+C to stop.\n\n";

    while (true)
    {
        JOYINFOEX info{};
        info.dwSize = sizeof(info);
        info.dwFlags = JOY_RETURNALL;

        MMRESULT result = joyGetPosEx(selected, &info);

        if (result != JOYERR_NOERROR)
        {
            std::cout << "Read error: " << result << "\n";
            break;
        }

        std::cout
            << "X: " << std::setw(5) << info.dwXpos
            << " | Y: " << std::setw(5) << info.dwYpos
            << " | Z: " << std::setw(5) << info.dwZpos
            << " | R: " << std::setw(5) << info.dwRpos
            << " | U: " << std::setw(5) << info.dwUpos
            << " | V: " << std::setw(5) << info.dwVpos
            << " | POV: " << std::setw(5) << info.dwPOV
            << " | Buttons: 0x" << std::hex
            << info.dwButtons << std::dec
            << "          \r" << std::flush;

        std::this_thread::sleep_for(
            std::chrono::milliseconds(50));
    }

    return 0;
}
