#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 700
#endif
#include "carmw/car_upgrade_files.h"
#include "carmw/car_md5.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"%d: %s (errno=%d)\n",__LINE__,#x,errno); exit(1); } } while(0)
static void directory(const char *path)
{
#ifdef _WIN32
    CHECK(_mkdir(path)==0);
#else
    CHECK(mkdir(path,0755)==0);
#endif
}
static void write_text(const char *path, const char *text)
{
    FILE *f=fopen(path,"wb"); CHECK(f); CHECK(fwrite(text,1,strlen(text),f)==strlen(text)); CHECK(fclose(f)==0);
}
static void expect(const char *path, const char *text)
{
    char buffer[1024]={0}; FILE *f=fopen(path,"rb"); CHECK(f);
    size_t n=fread(buffer,1,sizeof(buffer)-1,f); CHECK(!ferror(f)); fclose(f);
    CHECK(n==strlen(text) && !strcmp(buffer,text));
}
static void set_byte(const char *path, long offset, int value)
{
    FILE *f=fopen(path,"r+b"); CHECK(f);
    CHECK(fseek(f,offset,SEEK_SET)==0 && fputc(value,f)!=EOF && fclose(f)==0);
}
static void test_logo(void)
{
    const char *source="usb/sda1/LogoOn.fex",*installed="local/LogoOn.fex";
    const char *factory="local/LogoOff.fex",*temp="local/LogoOn.fex.upgrade-new";
    car_upgrade_package_t package;
    directory("local");
    write_text("usb/sda1/LogoOff.fex","ignored");
    CHECK(!car_upgrade_find_usb("usb",&package));
    write_text(source,"short");
    CHECK(car_upgrade_find_usb("usb",&package) && !strcmp(package.logo,source));
    write_text(installed,"original");
    bool changed=true;
    CHECK(!car_upgrade_install_logo(source,"local",&changed) && !changed);
    expect(installed,"original");
    directory("usb/sda1/logo_update");
    source="usb/sda1/logo_update/LogoOn.fex";
    write_text(factory,"template");
    set_byte(factory,17336832-1,0);
    CHECK(car_upgrade_copy_file(factory,source,0644));
    CHECK(car_upgrade_find_usb("usb",&package) && !strcmp(package.logo,source));
    char expected[33],actual[33],before[33];
    CHECK(car_md5_file(factory,before));
    /* Different print density is harmless, but the BMP layout must match. */
    set_byte(source,279040+38,0xc4);
    set_byte(source,279040+39,0x0e);
    set_byte(source,279040+42,0xc4);
    set_byte(source,279040+43,0x0e);
    set_byte(source,279040+28,16);
    CHECK(!car_upgrade_install_logo(source,"local",&changed) && !changed);
    expect(installed,"original");
    set_byte(source,279040+28,0);
    set_byte(source,279040+46,1);
    CHECK(!car_upgrade_install_logo(source,"local",&changed) && !changed);
    expect(installed,"original");
    set_byte(source,279040+46,0);
    set_byte(source,279040+54,1);
    set_byte(source,13187584,2);
    set_byte(source,14342656,3);
    set_byte(source,14340608,4); /* MAGIC.BIN must match the factory copy. */
    CHECK(!car_upgrade_install_logo(source,"local",&changed) && !changed);
    expect(installed,"original");
    struct stat st;
    CHECK(stat(temp,&st)!=0 && errno==ENOENT);
    set_byte(source,14340608,0);
    write_text(temp,"interrupted");
    CHECK(car_upgrade_install_logo(source,"local",&changed) && changed);
    CHECK(car_md5_file(source,expected) && car_md5_file(installed,actual) && !strcmp(expected,actual));
    CHECK(car_upgrade_install_logo(source,"local",&changed) && !changed);
    CHECK(car_md5_file(factory,actual) && !strcmp(before,actual));
    CHECK(stat(temp,&st)!=0 && errno==ENOENT);
    CHECK(stat("local/LogoOn.fex.bak",&st)!=0 && errno==ENOENT);
    CHECK(remove(source)==0 && remove(installed)==0 && remove(factory)==0);
    CHECK(remove("usb/sda1/LogoOn.fex")==0);
}
int main(void)
{
    /* Caller runs this executable in a fresh isolated directory. */
    directory("usb"); directory("usb/sdb1"); directory("usb/sda1");
    test_logo();
    write_text("usb/sdb1/firmware.BIN","abc");
    write_text("usb/sdb1/firmware.BIN.md5","900150983CD24FB0D6963F7D28E17F72 *firmware.BIN\n");
    car_upgrade_package_t package;
    CHECK(car_upgrade_find_usb("usb",&package));
    CHECK(!strcmp(package.mcu,"usb/sdb1/firmware.BIN"));
    char hash[33];
    CHECK(car_upgrade_verify(package.mcu,"installed.md5",hash)==1);
    CHECK(!strcmp(hash,"900150983cd24fb0d6963f7d28e17f72"));
    CHECK(car_upgrade_atomic_text("./installed.md5",hash));
    CHECK(car_upgrade_verify(package.mcu,"installed.md5",hash)==0);
    write_text(package.mcu,"bad");
    CHECK(car_upgrade_verify(package.mcu,"installed.md5",hash)==-1);
    CHECK(car_upgrade_verify(package.mcu,"missing-first-install.md5",hash)==-1);
    CHECK(car_upgrade_copy_file("installed.md5","./copy",0600)); expect("copy",hash);
    write_text("copy.upgrade-new","pending");
    CHECK(!car_upgrade_copy_file("installed.md5","./copy",0600)); expect("copy",hash);
    CHECK(remove("copy.upgrade-new")==0);
    CHECK(car_upgrade_atomic_text("./copy","replacement")); expect("copy","replacement");
    directory("usb/sda1/system_update"); directory("usb/sda1/system_update/bin");
    directory("usb/sda1/system_update/lib"); directory("usb/sda1/system_update/etc");
    directory("usb/sda1/system_update/res"); directory("usb/sda1/system_update/share");
    directory("usb/sda1/system_update/share/fonts");
    write_text("usb/sda1/system_update/bin/tool","new binary");
    write_text("usb/sda1/system_update/lib/library.so","new library");
    write_text("usb/sda1/system_update/etc/wpa_supplicant.conf","new config");
    write_text("usb/sda1/system_update/res/bootlogo.bmp","new logo");
    write_text("usb/sda1/system_update/share/fonts/new.ttf","new font");
    directory("target"); directory("target/usr"); directory("target/usr/bin"); directory("target/usr/lib");
    directory("target/usr/share"); directory("target/usr/share/fonts");
    directory("target/etc"); directory("target/mnt"); directory("target/mnt/resource");
    write_text("target/usr/share/fonts/old.ttf","old font");
    write_text("target/mnt/resource/bootlogo1.bmp","old logo");
    CHECK(car_upgrade_find_usb("usb",&package)); CHECK(package.system[0] && package.mcu[0]);
    bool changed=false;
    CHECK(car_upgrade_install_system(package.system,"target",&changed) && changed);
    expect("target/usr/bin/tool","new binary"); expect("target/usr/lib/library.so","new library");
    expect("target/etc/wpa_supplicant.conf","new config"); expect("target/mnt/resource/bootlogo.bmp","new logo");
    expect("target/usr/share/fonts/new.ttf","new font");
    FILE *f=fopen("target/usr/share/fonts/old.ttf","rb"); CHECK(!f);
    f=fopen("target/mnt/resource/bootlogo1.bmp","rb"); CHECK(!f);
#ifndef _WIN32
    directory("home");
    write_text("home/car_A","baseline"); write_text("home/boot_flag","0\n");
#ifdef CARMW_EMBED_ASSETS
    CHECK(chmod("home/car_A",0755)==0);
    directory("legacy"); directory("legacy/releases");
    directory("legacy/releases/11111111111111111111111111111111");
    const char *app="legacy/releases/11111111111111111111111111111111/car_dashboard_hml";
    write_text(app,"A"); CHECK(chmod(app,0755)==0);
    write_text("legacy/car_baseline","B"); CHECK(chmod("legacy/car_baseline",0755)==0);
    CHECK(symlink("releases/11111111111111111111111111111111/car_dashboard_hml","legacy/car_A")==0);
    car_upgrade_prune_releases("legacy");
    expect("legacy/car_baseline","B"); expect(app,"A");
    CHECK(symlink("car_baseline","legacy/car_B")==0);
    car_upgrade_prune_releases("legacy");
    struct stat slot;
    CHECK(lstat("legacy/car_A",&slot)==0 && S_ISREG(slot.st_mode));
    CHECK(lstat("legacy/car_B",&slot)==0 && S_ISREG(slot.st_mode));
    expect("legacy/car_A","A"); expect("legacy/car_B","B");
    CHECK(access("legacy/car_baseline",F_OK)<0 && errno==ENOENT);
    CHECK(access("legacy/releases",F_OK)<0 && errno==ENOENT);
#else
    directory("home/assets");
    write_text("home/assets/image.txt","baseline asset");
#endif
    write_text("usb/sda1/car_dashboard_hml","application one");
    CHECK(car_md5_file("usb/sda1/car_dashboard_hml",hash));
    CHECK(car_upgrade_install_app("usb/sda1/car_dashboard_hml","home",hash,&changed) && changed);
    expect("home/car_A","application one"); expect("home/car_B","baseline"); expect("home/boot_flag","0\n");
#ifdef CARMW_EMBED_ASSETS
    CHECK(lstat("home/car_A",&slot)==0 && S_ISREG(slot.st_mode));
    CHECK(lstat("home/car_B",&slot)==0 && S_ISREG(slot.st_mode));
    CHECK(access("home/car_baseline",F_OK)<0 && errno==ENOENT);
    CHECK(access("home/releases",F_OK)<0 && errno==ENOENT);
#else
    char first[512],asset[600];
    CHECK(realpath("home/car_A",first));
    char *slash=strrchr(first,'/'); CHECK(slash); *slash=0;
    snprintf(asset,sizeof(asset),"%s/assets/image.txt",first);
    expect(asset,"baseline asset");
#endif
    directory("usb/sda1/assets"); write_text("usb/sda1/assets/image.txt","updated asset");
    write_text("usb/sda1/car_dashboard_hml","application two");
    CHECK(car_md5_file("usb/sda1/car_dashboard_hml",hash));
    CHECK(car_upgrade_install_app("usb/sda1/car_dashboard_hml","home",hash,&changed) && changed);
    expect("home/car_A","application two"); expect("home/car_B","application one");
#ifndef CARMW_EMBED_ASSETS
    expect(asset,"baseline asset"); /* previous executable and resource pair survived */
    char second[CAR_UPGRADE_PATH];
    snprintf(second,sizeof(second),"home/releases/%s",hash);
    const char *stale="home/releases/00000000000000000000000000000000";
    directory(stale);
    CHECK(symlink(first,"home/releases/00000000000000000000000000000000/link-to-first")==0);
    directory("home/releases/notes");
    write_text("home/releases/notes/keep","keep");
    /* A startup sweep retries previously interrupted cleanup, once both slots are resolvable. */
    CHECK(rename("home/car_B","home/saved_B")==0);
    car_upgrade_prune_releases("home");
    struct stat st;
    CHECK(stat(stale,&st)==0);
    CHECK(rename("home/saved_B","home/car_B")==0);
    car_upgrade_prune_releases("home");
    CHECK(lstat(stale,&st)<0 && errno==ENOENT);
    expect("home/car_A","application two");
    expect(asset,"baseline asset");
#endif
    write_text("home/boot_flag","1\n");
    write_text("usb/sda1/car_dashboard_hml","application three");
    CHECK(car_md5_file("usb/sda1/car_dashboard_hml",hash));
    CHECK(car_upgrade_install_app("usb/sda1/car_dashboard_hml","home",hash,&changed) && changed);
    expect("home/car_A","application three"); expect("home/car_B","application one");
#ifndef CARMW_EMBED_ASSETS
    CHECK(lstat(second,&st)<0 && errno==ENOENT); /* B was running, so discard version two. */
    expect(asset,"baseline asset");
#endif
    write_text("usb/sda1/car_dashboard_hml","application four");
    CHECK(car_md5_file("usb/sda1/car_dashboard_hml",hash));
    CHECK(car_upgrade_install_app("usb/sda1/car_dashboard_hml","home",hash,&changed) && changed);
#ifndef CARMW_EMBED_ASSETS
    CHECK(lstat(first,&st)<0 && errno==ENOENT);
#endif
    expect("home/car_A","application four"); expect("home/car_B","application three");
    /* A failed copy/verification can also leave an unreferenced release. */
    CHECK(!car_upgrade_install_app("usb/sda1/car_dashboard_hml","home","00000000000000000000000000000000",&changed));
    CHECK(!changed);
    expect("home/car_A","application four"); expect("home/car_B","application three");
#ifdef CARMW_EMBED_ASSETS
    CHECK(access("home/car_A.upgrade-new",F_OK)<0 && errno==ENOENT);
    CHECK(access("home/car_baseline",F_OK)<0 && errno==ENOENT);
    CHECK(access("home/releases",F_OK)<0 && errno==ENOENT);
#else
    CHECK(lstat(stale,&st)<0 && errno==ENOENT);
    expect("home/releases/notes/keep","keep");
#endif
#endif
    puts("Upgrade package, checksum and atomic file tests passed"); return 0;
}
