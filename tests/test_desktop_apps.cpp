#include "sosos/desktop_apps.hpp"

using namespace sosos::desktop_apps;

namespace {
struct Fake {
    ProcessInfo processes[4]{};
    uint32_t count=0U;
    uint32_t terminated_pid=0U, terminated_generation=0U;
    char file[kEditorCapacity]{};
    uint32_t file_length=0U;
    bool fail_write=false;
};
bool enumerate(void* context,ProcessInfo* out,uint32_t capacity,uint32_t* count) noexcept {
    auto& f=*static_cast<Fake*>(context);
    if(out==nullptr||count==nullptr||f.count>capacity)return false;
    for(uint32_t i=0U;i<f.count;++i)out[i]=f.processes[i];
    *count=f.count;return true;
}
bool terminate(void* context,uint32_t pid,uint32_t generation) noexcept {
    auto& f=*static_cast<Fake*>(context);
    f.terminated_pid=pid;f.terminated_generation=generation;return true;
}
bool read_file(void* context,const char* path,char* out,uint32_t capacity,uint32_t* length) noexcept {
    auto& f=*static_cast<Fake*>(context);
    if(path==nullptr||out==nullptr||length==nullptr||f.file_length>=capacity)return false;
    for(uint32_t i=0U;i<f.file_length;++i)out[i]=f.file[i];
    *length=f.file_length;return true;
}
bool write_file(void* context,const char* path,const char* data,uint32_t length) noexcept {
    auto& f=*static_cast<Fake*>(context);
    if(f.fail_write||path==nullptr||data==nullptr||length>=kEditorCapacity)return false;
    for(uint32_t i=0U;i<length;++i)f.file[i]=data[i];
    f.file[length]='\0';f.file_length=length;return true;
}
bool persist(void* context,const sosos::desktop_env::Theme& theme) noexcept {
    auto& f=*static_cast<Fake*>(context);
    f.count=theme.dark?1U:0U;return true;
}
}

int main() {
    Fake fake{};
    TaskOperations tasks{&fake,enumerate,terminate};
    TaskManager manager;
    fake.count=2U;
    fake.processes[0]={10U,1U,4096U,120U,ProcessState::Running,{0U,0U,0U},"shell"};
    fake.processes[1]={11U,3U,8192U,80U,ProcessState::Sleeping,{0U,0U,0U},"display"};
    if(!manager.refresh(tasks)||manager.count()!=2U)return 1;
    if(!manager.select({11U,3U})||!manager.terminate_selected(tasks))return 2;
    if(fake.terminated_pid!=11U||fake.terminated_generation!=3U)return 3;
    if(manager.selected().pid!=0U)return 4;
    if(!manager.select({10U,1U}))return 5;
    fake.processes[0].generation=2U;
    if(!manager.refresh(tasks)||manager.selected().pid!=0U)return 6;
    fake.processes[0].cpu_basis_points=10001U;
    if(manager.refresh(tasks)||manager.at(0U)==nullptr||manager.at(0U)->generation!=2U)return 7;

    EditorStorage storage{&fake,read_file,write_file};
    TextEditor editor;
    const char initial[]="hello";
    for(uint32_t i=0U;i<5U;++i)fake.file[i]=initial[i];
    fake.file_length=5U;
    if(!editor.open("/notes.txt",storage)||editor.dirty()||editor.length()!=5U)return 8;
    const char utf8[]=" \xD9\x85";
    if(!editor.insert(utf8,3U)||!editor.dirty())return 9;
    if(!editor.backspace()||editor.length()!=6U)return 10;
    fake.fail_write=true;
    if(editor.save(storage)||!editor.dirty())return 11;
    fake.fail_write=false;
    if(!editor.save(storage)||editor.dirty()||fake.file_length!=6U)return 12;
    const char invalid[]="\xC0\xAF";
    if(editor.insert(invalid,2U))return 13;
    if(editor.open("../bad",storage))return 14;

    Settings settings;
    auto theme=settings.current();
    theme.colors.accent=0xFF123456U;
    if(!settings.preview(theme)||settings.current().colors.accent!=0xFF123456U)return 15;
    if(!settings.commit(&fake,persist)||settings.committed().colors.accent!=0xFF123456U)return 16;
    theme.corner_radius=100U;
    if(settings.preview(theme))return 17;
    theme=settings.committed();theme.colors.accent=0xFFABCDEFU;
    if(!settings.preview(theme))return 18;
    settings.rollback();
    if(settings.current().colors.accent!=0xFF123456U)return 19;
    return 0;
}
