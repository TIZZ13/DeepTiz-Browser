#include "defaultbrowser.h"
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QOperatingSystemVersion>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QCryptographicHash>
#include <QRandomGenerator>
#include <cerrno>
#ifndef Q_OS_WIN
# include <fcntl.h>
# include <sys/stat.h>
# include <unistd.h>
#endif
#ifdef Q_OS_WIN
# include <windows.h>
# include <shlwapi.h>
# include <shlobj.h>
#endif
namespace {
#ifdef Q_OS_WIN
const QString appName="DeepTiz Browser", prog="DeepTizBrowser.Url";
const QString registrations="HKEY_CURRENT_USER\\Software\\RegisteredApplications";
const QString capabilities="Software\\Clients\\StartMenuInternet\\DeepTiz Browser\\Capabilities";
bool registerPortableChoice(){
    // Only on a user's explicit request. Advertise a choice, never modify UserChoice or defaults.
    const QString exe=QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    if(!QFileInfo(exe).isFile()||exe.contains('"'))return false;
    QSettings cap("HKEY_CURRENT_USER\\"+capabilities,QSettings::NativeFormat);
    QSettings cl("HKEY_CURRENT_USER\\Software\\Classes\\"+prog,QSettings::NativeFormat);
    QSettings reg(registrations,QSettings::NativeFormat);
    cap.setValue("ApplicationName",appName);cap.setValue("ApplicationDescription",appName);
    cap.setValue("ApplicationIcon",QLatin1Char('"')+exe+QStringLiteral("\",0"));cap.setValue("URLAssociations/http",prog);cap.setValue("URLAssociations/https",prog);
    cl.setValue(".",appName);cl.setValue("URL Protocol","");cl.setValue("shell/open/command/.",QLatin1Char('"')+exe+QStringLiteral("\" \"%1\""));
    cap.sync();cl.sync();if(cap.status()!=QSettings::NoError||cl.status()!=QSettings::NoError)return false;
    reg.setValue(appName,capabilities);reg.sync();SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST,nullptr,nullptr);
    return reg.status()==QSettings::NoError;
}
bool supportsAppSettingsLink(){
    // Microsoft introduced app-specific links in the April 2023 Win11 updates.
    const int build=QOperatingSystemVersion::current().microVersion();
    if(build>22621)return true;
    if(build!=22000 && build!=22621)return false;
    QSettings info("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",QSettings::NativeFormat);
    const int revision=info.value("UBR",0).toInt();
    return revision>=(build==22000?1817:1555);
}
bool handles(const wchar_t*scheme){
    wchar_t result[512]={};DWORD size=512;
    return SUCCEEDED(AssocQueryStringW(ASSOCF_IS_PROTOCOL,ASSOCSTR_PROGID,scheme,nullptr,result,&size))&&QString::fromWCharArray(result).compare(prog,Qt::CaseInsensitive)==0;
}
#else
QString tool(const QString& name,const QStringList& args,int timeout=2000){
    const QString path=QStandardPaths::findExecutable(name);if(path.isEmpty())return {};
    QProcess p;p.setStandardInputFile(QProcess::nullDevice());p.setStandardErrorFile(QProcess::nullDevice());
    p.start(path,args);if(!p.waitForStarted(800))return {};
    if(!p.waitForFinished(timeout)){p.kill();p.waitForFinished(400);return {};}
    if(p.exitStatus()!=QProcess::NormalExit||p.exitCode()!=0)return {};
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}
// Portable registration is deliberately scoped to the canonical AppImage path.
QString portableImage(){
    const QFileInfo f(qEnvironmentVariable("APPIMAGE"));
    if(!f.isAbsolute()||!f.isFile()||!f.isExecutable())return {};
    const auto path=f.canonicalFilePath();
    if(path.isEmpty()||path.contains(QChar::Null))return {};
    for(const QChar c:path)if(c.category()==QChar::Other_Control)return {};
    return path;
}
QString portableId(const QString& image){
    return QStringLiteral("deeptiz-appimage-")+QString::fromLatin1(QCryptographicHash::hash(image.toUtf8(),QCryptographicHash::Sha256).toHex())+QStringLiteral(".desktop");
}
QString entryString(QString text){
    return text.replace("\\","\\\\");
}
QString portableExec(const QString& image){
    QString arg;
    for(const QChar c:image){
        if(c==QLatin1Char('%'))arg+=QStringLiteral("%%");
        else{
            if(c==QLatin1Char('\\')||c==QLatin1Char('"')||c==QLatin1Char('$')||c==QLatin1Char('`'))arg+=QLatin1Char('\\');
            arg+=c;
        }
    }
    return QStringLiteral("/usr/bin/env -- ")+entryString(QLatin1Char('"')+arg+QStringLiteral("\" %U"));
}
// Never traverse a symlink or replace a desktop entry. openat keeps every
// operation anchored to the verified directory even if a pathname is swapped.
int applicationsDir(bool create){
    const QString path=QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    if(!QDir::isAbsolutePath(path)||geteuid()==0)return -1;
    for(const QChar c:path)if(c.category()==QChar::Other_Control)return -1;
    int fd=open("/",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    for(const auto& part:QDir::cleanPath(path).split('/',Qt::SkipEmptyParts)){
        if(fd<0)break;
        const QByteArray name=QFile::encodeName(part);
        int next=openat(fd,name.constData(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if(next<0&&create&&mkdirat(fd,name.constData(),0700)==0)
            next=openat(fd,name.constData(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        close(fd);fd=next;
        struct stat ancestor{};
        if(fd>=0&&(fstat(fd,&ancestor)!=0||(ancestor.st_uid!=0&&ancestor.st_uid!=geteuid())||
            ((ancestor.st_mode&0022)!=0&&!(ancestor.st_uid==0&&(ancestor.st_mode&S_ISVTX))))){close(fd);return -1;}
    }
    struct stat st{};
    if(fd>=0&&(fstat(fd,&st)!=0||st.st_uid!=geteuid()||(st.st_mode&0022)!=0)){close(fd);return -1;}
    return fd;
}
bool exactEntry(int dir,const QByteArray& name,const QByteArray& contents){
    const int fd=openat(dir,name.constData(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if(fd<0)return false;
    struct stat st{};bool ok=fstat(fd,&st)==0&&S_ISREG(st.st_mode)&&st.st_uid==geteuid()&&(st.st_mode&0022)==0&&st.st_size==contents.size();
    QByteArray bytes;
    char buffer[4096];
    while(ok&&bytes.size()<contents.size()){
        const auto n=read(fd,buffer,qMin<qsizetype>(sizeof(buffer),contents.size()-bytes.size()));
        if(n<=0){ok=false;break;}bytes.append(buffer,n);
    }
    close(fd);return ok&&bytes==contents;
}
bool createEntry(int dir,const QByteArray& name,const QByteArray& contents){
    if(exactEntry(dir,name,contents))return true;
    QByteArray temp;
    int fd=-1;
    for(int attempt=0;attempt<8&&fd<0;++attempt){
        temp=QByteArray(".deeptiz-registration-")+QByteArray::number(QRandomGenerator::system()->generate64(),16);
        fd=openat(dir,temp.constData(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
        if(fd<0&&errno!=EEXIST)return false;
    }
    if(fd<0)return false;
    struct stat created{},current{};
    const bool owned=fstat(fd,&created)==0;
    qsizetype offset=0;
    while(offset<contents.size()){
        const auto n=write(fd,contents.constData()+offset,contents.size()-offset);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)break;
        offset+=n;
    }
    const auto sameTemp=[&](){
        return owned&&fstatat(dir,temp.constData(),&current,AT_SYMLINK_NOFOLLOW)==0&&
               current.st_dev==created.st_dev&&current.st_ino==created.st_ino;
    };
    bool published=false;
    // Publish only a fully written file, atomically, without replacing an
    // existing registration. Both names are anchored to the verified dir.
    if(offset==contents.size()&&fsync(fd)==0&&sameTemp())
        published=linkat(dir,temp.constData(),dir,name.constData(),0)==0;
    // Never delete a conflict or a temporary pathname changed by someone else.
    if(sameTemp())(void)unlinkat(dir,temp.constData(),0);
    close(fd);
    if(published&&fsync(dir)!=0)return false;
    return exactEntry(dir,name,contents);
}
QByteArray portableEntry(const QString& image,const QString& icon){
    return (QStringLiteral("[Desktop Entry]\nType=Application\nName=DeepTiz Browser (AppImage)\nExec=")+portableExec(image)+
        QStringLiteral("\nIcon=")+entryString(icon)+QStringLiteral("\nTerminal=false\nCategories=Network;WebBrowser;\nMimeType=x-scheme-handler/http;x-scheme-handler/https;\n")).toUtf8();
}
QString portableDesktop(bool create){
    const auto image=portableImage();if(image.isEmpty()||!QFileInfo(QStringLiteral("/usr/bin/env")).isExecutable())return {};
    const auto id=portableId(image);
    const auto filename=id.toUtf8();
    const int dir=applicationsDir(create);if(dir<0)return {};
    const auto iconName=id.chopped(8)+QStringLiteral(".png");
    const auto iconPath=QDir(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation)).filePath(iconName);
    QFile iconResource(QStringLiteral(":/images/logo-64.png"));
    const auto iconBytes=iconResource.open(QIODevice::ReadOnly)?iconResource.readAll():QByteArray();
    const auto icon=iconBytes.isEmpty()?QStringLiteral("deeptiz-browser"):iconPath;
    const auto entry=portableEntry(image,icon);
    // Exact contents are required, not just a filename or hash.
    bool ok=exactEntry(dir,filename,entry)&&(iconBytes.isEmpty()||exactEntry(dir,iconName.toUtf8(),iconBytes));
    if(create&&!ok){
        // A conflicting entry anywhere in the desktop search path must be
        // left alone; never shadow a different program's registration.
        if(QStandardPaths::locate(QStandardPaths::ApplicationsLocation,id).isEmpty()){
            const bool iconOk=iconBytes.isEmpty()||createEntry(dir,iconName.toUtf8(),iconBytes);
            if(iconOk)ok=createEntry(dir,filename,entry);
        }
    }
    close(dir);
    return ok&&portableImage()==image?id:QString();
}
QString desktopId(){
    const bool flat=QFileInfo::exists("/.flatpak-info");const QString exe=QCoreApplication::applicationFilePath();
    if(flat)return QStringLiteral("io.github.tizz13.DeepTizBrowser.desktop");
    // AppImage launchers may include an integration-generated prefix: only select
    // an entry matching this exact AppImage executable, never another program.
    const QString image=qEnvironmentVariable("APPIMAGE");
    if(!image.isEmpty()){
        const auto canonical=portableImage();if(canonical.isEmpty())return {};
        const auto generated=portableDesktop(false);if(!generated.isEmpty())return generated;
        for(const auto&dir:QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation)){
            const auto ents=QDir(dir).entryList({"*.desktop"},QDir::Files|QDir::Readable);
            for(const auto&ent:ents){
                if(!ent.contains("deeptiz",Qt::CaseInsensitive)||ent.startsWith("deeptiz-appimage-"))continue;
                QSettings d(QDir(dir).filePath(ent),QSettings::IniFormat);d.beginGroup("Desktop Entry");
                const auto cmd=QProcess::splitCommand(d.value("Exec").toString());
                if(!cmd.isEmpty()&&QFileInfo(cmd.first()).canonicalFilePath()==canonical)return ent;
            }
        }
        return {};
    }
    const auto id=QStringLiteral("deeptiz-browser.desktop");
    if(!QStandardPaths::locate(QStandardPaths::ApplicationsLocation,id).isEmpty())return id;
    return {};
}
#endif
}
QString dt::windowsEdition(){
#ifdef Q_OS_WIN
    return QOperatingSystemVersion::current().microVersion()>=22000?QStringLiteral("11"):QStringLiteral("10");
#else
    return {};
#endif
}
bool dt::supportsTargetedDefaultPage(){
#ifdef Q_OS_WIN
    return supportsAppSettingsLink();
#else
    return false;
#endif
}
bool dt::isDefaultBrowser(){
#ifdef Q_OS_WIN
    return handles(L"http")&&handles(L"https");
#else
    const auto d=desktopId();if(d.isEmpty())return false;
    return tool("xdg-mime",{"query","default","x-scheme-handler/http"})==d
        &&tool("xdg-mime",{"query","default","x-scheme-handler/https"})==d;
#endif
}
QVariantMap dt::setDefaultBrowser(){
    bool good=isDefaultBrowser(),manual=false;QString msg;
    if(!good){
#ifdef Q_OS_WIN
        registerPortableChoice(); // Also repairs older installs lacking application registration.
        QSettings registered(registrations,QSettings::NativeFormat);bool target=registered.value(appName).toString()==capabilities;
        const QUrl direct(QStringLiteral("ms-settings:defaultapps?registeredAppUser=DeepTiz%20Browser"));
        bool opened=target && supportsAppSettingsLink() && QDesktopServices::openUrl(direct);
        if(!opened)opened=QDesktopServices::openUrl(QUrl("ms-settings:defaultapps"));
        manual=true;msg=QStringLiteral("В Windows нажмите «По умолчанию» для DeepTiz. Если такой кнопки нет, выберите DeepTiz для HTTP и HTTPS.");
#else
        QString d=desktopId();
        if(d.isEmpty()&&!qEnvironmentVariableIsEmpty("APPIMAGE"))d=portableDesktop(true);
        if(!d.isEmpty()){
            // Set just the two link schemes; do not claim HTML documents or other handlers.
            tool("xdg-mime",{"default",d,"x-scheme-handler/http","x-scheme-handler/https"},3500);
            good=isDefaultBrowser();
            if(!good){tool("xdg-settings",{"set","default-web-browser",d},3500);good=isDefaultBrowser();}
        }
        manual=!good;
        if(!good)msg=qEnvironmentVariableIsEmpty("APPIMAGE")?QStringLiteral("Система не подтвердила выбор автоматически. Открой настройки системы → «Приложения по умолчанию» и выбери DeepTiz Browser."):QStringLiteral("Система не подтвердила выбор автоматически. Проверь, что файл AppImage остался на месте и доступен для запуска, затем повтори выбор. Если регистрация недоступна, используй интеграцию AppImage с меню приложений и настройки браузера по умолчанию.");
#endif
    }
    if(good)msg=QStringLiteral("Готово: DeepTiz Browser выбран браузером по умолчанию.");
    return {{"ok",good},{"isDefault",good},{"manual",manual},{"message",msg}};
}
