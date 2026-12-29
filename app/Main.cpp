#include "MainView.h"
#include <visage/app.h>

#ifdef _WIN32
#include <windows.h>
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
#else
int main() {
#endif
    SynthTasks tasks(defaultBackupFolder());
    sayFirstSteps(tasks);
    visage::ApplicationWindow window;
    MainView view(tasks);
    window.addChild(view);
    window.onResize() += [&] { view.setBounds(0, 0, window.width(), window.height()); };
    window.onCloseRequested() = [&] { return view.requestClose([&window] { window.close(); }); };
    window.setTitle("Prophet-6 Editor");
    window.show(760, 700);
    window.runEventLoop();
    return 0;
}
