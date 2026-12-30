#include "defaultbrowser.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QJsonDocument>
#include <cstdio>
int main(int argc,char**argv){QCoreApplication a(argc,argv);
if(argc!=2)return 2;
if(a.arguments().last()=="query")return dt::isDefaultBrowser()?0:1;
auto r=dt::setDefaultBrowser();puts(QJsonDocument(QJsonObject::fromVariantMap(r)).toJson().constData());return r.value("isDefault").toBool()?0:1;}
