
#include <windows.h>
#include <mmsystem.h>
#include <iostream>

#pragma comment(lib, "winmm.lib")

int main()
{
    std::cout << "Laptop2Pad - Joystick Detection\n\n";

    UINT count = joyGetNumDevs();

    std::cout << "Joystick slots: " << count << "\n\n";

    for (UINT i = 0; i < count; i++)
    {
        JOYCAPS caps{};

        MMRESULT result =
            joyGetDevCaps(i, &caps, sizeof(caps));

        if (result == JOYERR_NOERROR)
        {
            std::cout << "ID: " << i << "\n";
            std::cout << "Name: " << caps.szPname << "\n";
            std::cout << "Buttons: " << caps.wNumButtons << "\n";
            std::cout << "X range: "
                      << caps.wXmin << " - " << caps.wXmax << "\n\n";
        }
    }

    std::cout << "Detection finished.\n";
    return 0;
}
