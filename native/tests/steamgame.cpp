// A program of the game's name that starts, pumps and closes a Steam library as a game does (tests/test_steam.py). NOT the game.
#include <stdio.h>
#include <unistd.h>
extern "C" bool SteamAPI_Init();
extern "C" void SteamAPI_RunCallbacks();
extern "C" void SteamAPI_Shutdown();
int main(int, char** argv)
{
    usleep(700000);                       // (the module waits for the game's Steam)
    if (!SteamAPI_Init()) return 1;
    // until its parent says so: the file named by the first argument
    for (int i = 0; i < 60000 && access(argv[1], F_OK); i++) { SteamAPI_RunCallbacks(); usleep(2000); }
    SteamAPI_Shutdown();
    printf("closed\n");
    return 0;
}
