#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 700
#endif
#include "carmw/car_upgrade_files.h"
#include "carmw/car_md5.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <direct.h>
#define sync_file _commit
#else
#include <ftw.h>
#define sync_file fsync
#endif
#ifndef O_BINARY
#define O_BINARY 0
#endif

static bool path_join(char out[CAR_UPGRADE_PATH], const char *a, const char *b)
{
    int n=snprintf(out,CAR_UPGRADE_PATH,"%s/%s",a,b);
    return n>0 && n<CAR_UPGRADE_PATH;
}
static bool plain(const char *path, bool directory)
{
    struct stat st;
#ifdef _WIN32
    DWORD attr=GetFileAttributesA(path);
    if(attr==INVALID_FILE_ATTRIBUTES || (attr&FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    if(stat(path,&st)!=0) return false;
#else
    if(lstat(path,&st)!=0 || S_ISLNK(st.st_mode)) return false;
#endif
    return directory ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode);
}
static bool make_dir(const char *path)
{
    if(plain(path,true)) return true;
#ifdef _WIN32
    return _mkdir(path)==0;
#else
    return mkdir(path,0755)==0;
#endif
}
static bool sync_parent(const char *path)
{
#ifdef _WIN32
    (void)path; return true; /* Windows test backend; BOARD always uses POSIX. */
#else
    char parent[CAR_UPGRADE_PATH];
    if(strlen(path)>=sizeof(parent)) return false;
    strcpy(parent,path); char *p=strrchr(parent,'/'); if(!p) return false;
    *p=0; int fd=open(parent[0]?parent:"/",O_RDONLY|O_DIRECTORY);
    if(fd<0) return false;
    bool ok=fsync(fd)==0; close(fd); return ok;
#endif
}
static bool replace(const char *source, const char *destination)
{
#ifdef _WIN32
    return MoveFileExA(source,destination,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
    return rename(source,destination)==0 && sync_parent(destination);
#endif
}
static bool finish_file(FILE *file)
{
    bool ok=fflush(file)==0;
    if(sync_file(fileno(file))!=0) ok=false;
    if(fclose(file)!=0) ok=false;
    return ok;
}
bool car_upgrade_atomic_text(const char *path, const char *text)
{
    char temp[CAR_UPGRADE_PATH];
    int n=snprintf(temp,sizeof(temp),"%s.upgrade-new",path);
    if(n<0 || n>=(int)sizeof(temp)) return false;
    /* Never follow a package-controlled or stale temporary symlink. */
    FILE *probe=fopen(temp,"rb"); if(probe) { fclose(probe); return false; }
    int fd=open(temp,O_WRONLY|O_CREAT|O_EXCL|O_BINARY,0644); if(fd<0) return false;
    FILE *file=fdopen(fd,"wb"); if(!file) { close(fd); remove(temp); return false; }
    bool ok=fwrite(text,1,strlen(text),file)==strlen(text);
    if(!finish_file(file)) ok=false;
    if(ok) ok=replace(temp,path);
    if(!ok) remove(temp);
    return ok;
}
static bool copy_to_new_file(const char *source, const char *temp, unsigned mode, size_t limit)
{
    if(!plain(source,false)) return false;
    FILE *in=fopen(source,"rb"); if(!in) return false;
    int fd=open(temp,O_WRONLY|O_CREAT|O_EXCL|O_BINARY,mode);
    if(fd<0) { fclose(in); return false; }
    FILE *out=fdopen(fd,"wb");
    if(!out) { close(fd); fclose(in); remove(temp); return false; }
    uint8_t block[16384]; size_t count; bool ok=true;
    while((count=fread(block,1,sizeof(block),in))!=0) {
        if(count>limit || fwrite(block,1,count,out)!=count) { ok=false; break; }
        limit-=count;
    }
    if(ferror(in)) ok=false;
    fclose(in);
    if(chmod(temp,(int)mode)!=0) ok=false;
    if(!finish_file(out)) ok=false;
    if(!ok) remove(temp);
    return ok;
}
bool car_upgrade_copy_file(const char *source, const char *destination, unsigned mode)
{
    char temp[CAR_UPGRADE_PATH];
    int n=snprintf(temp,sizeof(temp),"%s.upgrade-new",destination);
    if(n<0 || n>=(int)sizeof(temp) || !copy_to_new_file(source,temp,mode,SIZE_MAX)) return false;
    if(replace(temp,destination)) return true;
    remove(temp);
    return false;
}
static bool suffix(const char *name, const char *tail)
{
    size_t n=strlen(name), t=strlen(tail);
    if(n<t) return false;
    for(size_t i=0;i<t;++i) {
        char c=name[n-t+i]; if(c>='A' && c<='Z') c=(char)(c+'a'-'A');
        if(c!=tail[i]) return false;
    }
    return true;
}
static bool valid_entry(const char *name)
{
    return name[0] && strcmp(name,".") && strcmp(name,"..") &&
           !strchr(name,'/') && !strchr(name,'\\') && !strchr(name,'\n') && !strchr(name,'\r');
}
bool car_upgrade_scan_volume(const char *volume, car_upgrade_package_t *p)
{
    memset(p,0,sizeof(*p));
    if(strlen(volume)>=sizeof(p->volume) || !plain(volume,true)) return false;
    strcpy(p->volume,volume); char path[CAR_UPGRADE_PATH];
    if(path_join(path,volume,"car_dashboard_hml") && plain(path,false)) strcpy(p->app,path);
    if(path_join(path,volume,"system_update") && plain(path,true)) strcpy(p->system,path);
    char logo_dir[CAR_UPGRADE_PATH];
    if(path_join(logo_dir,volume,"logo_update") && plain(logo_dir,true) &&
       path_join(path,logo_dir,"LogoOn.fex") && plain(path,false)) strcpy(p->logo,path);
    else if(path_join(path,volume,"LogoOn.fex") && plain(path,false)) strcpy(p->logo,path);
    DIR *d=opendir(volume); if(!d) return false;
    struct dirent *e;
    while((e=readdir(d))) {
        if(!valid_entry(e->d_name) || !suffix(e->d_name,".bin")) continue;
        if(path_join(path,volume,e->d_name) && plain(path,false) &&
           (!p->mcu[0] || strcmp(path,p->mcu)<0)) strcpy(p->mcu,path);
    }
    closedir(d); return p->app[0] || p->mcu[0] || p->system[0] || p->logo[0];
}
bool car_upgrade_find_usb(const char *root, car_upgrade_package_t *p)
{
    memset(p,0,sizeof(*p)); DIR *d=opendir(root); if(!d) return false;
    struct dirent *e; char path[CAR_UPGRADE_PATH]; car_upgrade_package_t candidate;
    while((e=readdir(d))) {
        if(!valid_entry(e->d_name) || !path_join(path,root,e->d_name)) continue;
        if(car_upgrade_scan_volume(path,&candidate)) {
            if(!p->volume[0] || strcmp(candidate.volume,p->volume)<0) strcpy(p->volume,candidate.volume);
            if(candidate.app[0] && (!p->app[0] || strcmp(candidate.app,p->app)<0)) strcpy(p->app,candidate.app);
            if(candidate.mcu[0] && (!p->mcu[0] || strcmp(candidate.mcu,p->mcu)<0)) strcpy(p->mcu,candidate.mcu);
            if(candidate.system[0] && (!p->system[0] || strcmp(candidate.system,p->system)<0)) strcpy(p->system,candidate.system);
            if(candidate.logo[0] && (!p->logo[0] || strcmp(candidate.logo,p->logo)<0)) strcpy(p->logo,candidate.logo);
        }
    }
    closedir(d); return p->volume[0]!=0;
}
int car_upgrade_verify(const char *source, const char *local, char hash[33])
{
    char sidecar[CAR_UPGRADE_PATH], actual[33], installed[33];
    int n=snprintf(sidecar,sizeof(sidecar),"%s.md5",source);
    if(n<0 || n>=(int)sizeof(sidecar) || !car_md5_read_sidecar(sidecar,hash) ||
       !car_md5_file(source,actual) || strcmp(hash,actual)) return -1;
    if(local && car_md5_read_sidecar(local,installed) && !strcmp(installed,hash)) return 0;
    return 1;
}

/* Current KickPi FAT16 template from make_bootlogo.py. BOOTLOGO.BMP occupies
 * clusters 2, 6305..6867 and 6869..8330. Cluster 6868 contains MAGIC.BIN.
 * Trust only the local factory template, never cluster offsets from USB. */
enum {
    LOGO_DATA=279040, LOGO_CLUSTER=2048, LOGO_SIZE=17336832,
    LOGO_BMP_BYTES=54+1920*720*3
};
static bool same_region(FILE *a, FILE *b, long start, long end)
{
    if(fseek(a,start,SEEK_SET) || fseek(b,start,SEEK_SET)) return false;
    unsigned char x[8192],y[8192];
    while(start<end) {
        size_t n=(size_t)(end-start);
        if(n>sizeof(x)) n=sizeof(x);
        if(fread(x,1,n,a)!=n || fread(y,1,n,b)!=n || memcmp(x,y,n)) return false;
        start+=(long)n;
    }
    return true;
}
static bool matches_logo_template(const char *image, const char *factory)
{
    FILE *a=fopen(image,"rb"),*b=fopen(factory,"rb");
    const long second=LOGO_DATA+(6305-2)*LOGO_CLUSTER;
    const long magic=LOGO_DATA+(6868-2)*LOGO_CLUSTER;
    const long last=magic+LOGO_CLUSTER;
    const long end=last+LOGO_BMP_BYTES-LOGO_CLUSTER-(magic-second);
    /* BMP exporters vary biXPelsPerMeter and biYPelsPerMeter (bytes 38..45).
     * Keep the rest of the header, filesystem, other resources and padding exact. */
    bool ok=a && b && same_region(a,b,0,LOGO_DATA+38) &&
        same_region(a,b,LOGO_DATA+46,LOGO_DATA+54) &&
        same_region(a,b,LOGO_DATA+LOGO_CLUSTER,second) &&
        same_region(a,b,magic,last) && same_region(a,b,end,LOGO_SIZE);
    if(a) fclose(a);
    if(b) fclose(b);
    return ok;
}
static bool logo_size_ok(const char *path)
{
    struct stat st;
    return plain(path,false) && stat(path,&st)==0 && st.st_size==LOGO_SIZE;
}
bool car_upgrade_install_logo(const char *source, const char *home, bool *changed)
{
    char target[CAR_UPGRADE_PATH],temp[CAR_UPGRADE_PATH],factory[CAR_UPGRADE_PATH];
    char expected[33],actual[33];
    *changed=false;
    if(!path_join(target,home,"LogoOn.fex") || !path_join(factory,home,"LogoOff.fex") ||
       !path_join(temp,home,"LogoOn.fex.upgrade-new")) return false;
    /* The single upgrade worker owns this scratch file, including after power loss. */
    if(plain(temp,false) && remove(temp)!=0) return false;
    if(!logo_size_ok(source) || !logo_size_ok(factory) || !car_md5_file(source,expected)) return false;
    if(logo_size_ok(target) && car_md5_file(target,actual) && !strcmp(expected,actual))
        return matches_logo_template(target,factory);
    if(!copy_to_new_file(source,temp,0644,LOGO_SIZE)) return false;
    if(!logo_size_ok(temp) || !car_md5_file(temp,actual) || strcmp(expected,actual) ||
       !matches_logo_template(temp,factory) || !replace(temp,target)) {
        remove(temp);
        return false;
    }
    *changed=true;
    return true;
}

/* Recursive package trees contain regular files and directories only. */
static bool tree_copy(const char *source, const char *destination, unsigned default_mode)
{
    if(!plain(source,true) || !make_dir(destination)) return false;
    DIR *d=opendir(source); if(!d) return false;
    bool ok=true; struct dirent *e; char from[CAR_UPGRADE_PATH],to[CAR_UPGRADE_PATH];
    while((e=readdir(d))) {
        if(!strcmp(e->d_name,".") || !strcmp(e->d_name,"..")) continue;
        if(!valid_entry(e->d_name) || !path_join(from,source,e->d_name) ||
           !path_join(to,destination,e->d_name)) { ok=false; break; }
        if(plain(from,true)) { if(!tree_copy(from,to,default_mode)) ok=false; }
        else {
            unsigned mode=default_mode;
            struct stat st;
            if(stat(to,&st)==0) mode=(unsigned)st.st_mode&0777U;
            else if(strstr(to,"/etc/init.d/")) mode=0755;
            else if(strstr(to,"wpa_supplicant")) mode=0600;
            if(!car_upgrade_copy_file(from,to,mode)) ok=false;
        }
    }
    closedir(d); return ok && sync_parent(destination);
}
static bool remove_regular_tree(const char *root)
{
    DIR *d=opendir(root); if(!d) return errno==ENOENT;
    struct dirent *e; bool ok=true; char path[CAR_UPGRADE_PATH];
    while((e=readdir(d))) {
        if(!strcmp(e->d_name,".") || !strcmp(e->d_name,"..")) continue;
        if(!valid_entry(e->d_name) || !path_join(path,root,e->d_name)) { ok=false; break; }
        if(plain(path,true)) { if(!remove_regular_tree(path)) ok=false; }
        else if(!plain(path,false) || remove(path)!=0) ok=false;
    }
    closedir(d); return ok;
}
bool car_upgrade_install_system(const char *package, const char *root, bool *changed)
{
    static const char *const from[]={"bin","lib","share/fonts","etc","res"};
    static const char *const to[]={"usr/bin","usr/lib","usr/share/fonts","etc","mnt/resource"};
    bool ok=true, any=false; char source[CAR_UPGRADE_PATH],target[CAR_UPGRADE_PATH];
    *changed=false;
    for(unsigned i=0;i<5;++i) {
        if(!path_join(source,package,from[i]) || !path_join(target,root,to[i])) return false;
        struct stat st; if(stat(source,&st)!=0 && errno==ENOENT) continue;
        any=true;
        /* A partially installed component still needs a reboot; never hide that fact. */
        *changed=true;
        if(i==2 && !remove_regular_tree(target)) { ok=false; continue; }
        if(i==4) {
            char logo[CAR_UPGRADE_PATH];
            if(path_join(logo,target,"bootlogo1.bmp") && plain(logo,false) && remove(logo)!=0) ok=false;
        }
        if(!tree_copy(source,target,i==0?0755:0644)) ok=false;
    }
    return any && ok;
}
#ifndef _WIN32
static int remove_release_entry(const char *path, const struct stat *st, int type, struct FTW *walk)
{
    (void)st;
    (void)walk;
    if(type == FTW_DNR || type == FTW_NS) return -1;
    return remove(path);
}

static bool contains_target(const char *directory, const char *target)
{
    size_t n = strlen(directory);
    return strncmp(directory, target, n) == 0 && target[n] == '/';
}

#ifdef CARMW_EMBED_ASSETS
/* Keep the executable inode while atomically replacing a legacy symlink.
 * A hard link needs no second copy of the program on UBIFS. */
static bool link_slot(const char *target, const char *slot)
{
    char tmp[CAR_UPGRADE_PATH];
    int n=snprintf(tmp,sizeof(tmp),"%s.slot-new",slot);
    if(n<0 || n>=(int)sizeof(tmp)) return false;
    if(unlink(tmp)!=0 && errno!=ENOENT) return false;
    if(link(target,tmp)!=0) return false;
    bool ok=replace(tmp,slot);
    /* rename is a no-op if an interrupted publication left both slots identical. */
    unlink(tmp);
    return ok;
}

static void migrate_slot(const char *slot, const char *releases, const char *baseline)
{
    if(plain(slot,false)) return;
    char *target=realpath(slot,NULL);
    if(!target) return;
    bool managed=!strcmp(target,baseline);
    if(contains_target(releases,target)) {
        const char *hash=target+strlen(releases)+1;
        char assets[CAR_UPGRADE_PATH];
        struct stat st;
        /* Retain the original cwd for old binaries with external assets. */
        int n=snprintf(assets,sizeof(assets),"%s/%.32s/assets",releases,hash);
        if(strspn(hash,"0123456789abcdef")==32 && !strcmp(hash+32,"/car_dashboard_hml") &&
           n>0 && n<(int)sizeof(assets)) {
            managed=lstat(assets,&st)!=0 && errno==ENOENT;
        }
    }
    if(managed && plain(target,false) && access(target,X_OK)==0 && !link_slot(target,slot))
        fprintf(stderr,"upgrade: keeping legacy slot %s\n",slot);
    free(target);
}
#endif

void car_upgrade_prune_releases(const char *home)
{
    char releases[CAR_UPGRADE_PATH], a[CAR_UPGRADE_PATH], b[CAR_UPGRADE_PATH];
    char *base = realpath(home, NULL);
    if(!base) return;
    bool paths_ok = path_join(releases, base, "releases") &&
                    path_join(a, base, "car_A") && path_join(b, base, "car_B");
    if(!paths_ok) { free(base); return; }
#ifdef CARMW_EMBED_ASSETS
    char baseline[CAR_UPGRADE_PATH];
    if(path_join(baseline,base,"car_baseline") && access(a,X_OK)==0 && access(b,X_OK)==0) {
        migrate_slot(a,releases,baseline);
        migrate_slot(b,releases,baseline);
        if(plain(a,false) && plain(b,false) && plain(baseline,false) && sync_parent(a)) {
            if(unlink(baseline)==0) (void)sync_parent(a);
            else fprintf(stderr,"upgrade: could not remove obsolete baseline\n");
        }
    }
#endif
    free(base);
    if(!plain(releases, true)) return;

    char *target_a = realpath(a, NULL);
    char *target_b = realpath(b, NULL);
    /* Only prune when both boot entries can be accounted for. */
    DIR *dir = target_a && target_b && sync_parent(a) ? opendir(releases) : NULL;
    if(dir) {
        struct dirent *entry;
        while((entry = readdir(dir))) {
            const char *name = entry->d_name;
            if(strlen(name) != 32 || strspn(name, "0123456789abcdef") != 32) continue;
            char path[CAR_UPGRADE_PATH];
            if(!path_join(path, releases, name) || contains_target(path, target_a) ||
               contains_target(path, target_b) || !plain(path, true)) continue;
            if(nftw(path, remove_release_entry, 16, FTW_DEPTH | FTW_PHYS | FTW_MOUNT) != 0)
                fprintf(stderr, "upgrade: could not remove old release %s\n", path);
        }
        closedir(dir);
        (void)rmdir(releases); /* Only if no legacy or unrelated entries remain. */
    }
    free(target_a);
    free(target_b);
}

static bool publish_link(const char *target, const char *link)
{
    char temp[CAR_UPGRADE_PATH];
    int n=snprintf(temp,sizeof(temp),"%s.upgrade-new",link);
    if(n<0 || n>=(int)sizeof(temp) || symlink(target,temp)!=0) return false;
    if(!replace(temp,link)) { unlink(temp); return false; }
    return true;
}
static bool install_app(const char *source, const char *home, const char hash[33], bool *changed)
{
    char canonical_home[CAR_UPGRADE_PATH];
    char *resolved_home=realpath(home,NULL);
    if(!resolved_home || strlen(resolved_home)>=sizeof(canonical_home)) { free(resolved_home); return false; }
    strcpy(canonical_home,resolved_home); free(resolved_home); home=canonical_home;
    char executable[CAR_UPGRADE_PATH];
    char a[CAR_UPGRADE_PATH],b[CAR_UPGRADE_PATH],flag[CAR_UPGRADE_PATH],md5[CAR_UPGRADE_PATH];
    char old[CAR_UPGRADE_PATH],actual[33];
    if(!path_join(a,home,"car_A") || !path_join(b,home,"car_B") ||
       !path_join(flag,home,"boot_flag") || !path_join(md5,home,"car_dashboard_hml.md5")) return false;
    /* Resolve the active application before changing either A/B name. */
    FILE *f=fopen(flag,"rb"); int active=f?fgetc(f):'0'; if(f) fclose(f);
    char *resolved=realpath(active=='1'?b:a,NULL);
    if(!resolved || strlen(resolved)>=sizeof(old)) { free(resolved); return false; }
    strcpy(old,resolved); free(resolved);
#ifdef CARMW_EMBED_ASSETS
    if(!path_join(executable,home,"car_A.upgrade-new") || !plain(old,false)) return false;
    if(plain(executable,false) && unlink(executable)!=0) return false;
    if(!copy_to_new_file(source,executable,0755,SIZE_MAX)) return false;
    bool ok=car_md5_file(executable,actual) && !strcmp(actual,hash);
    if(ok && active!='1') {
        /* A legacy release with external resources must retain its working directory. */
        ok=!strcmp(old,a) ? link_slot(old,b) : publish_link(old,b);
        if(ok) ok=car_upgrade_atomic_text(flag,"1\n");
    }
    if(ok) {
        ok=replace(executable,a);
        if(ok) {
            *changed=true;
            ok=car_upgrade_atomic_text(flag,"0\n") && car_upgrade_atomic_text(md5,hash);
        }
    }
    if(!ok) unlink(executable);
    return ok;
#else
    char releases[CAR_UPGRADE_PATH], release[CAR_UPGRADE_PATH];
    if(!path_join(releases,home,"releases") || !make_dir(releases) ||
       !path_join(release,releases,hash) || !make_dir(release) ||
       !path_join(executable,release,"car_dashboard_hml")) return false;
    if(!car_upgrade_copy_file(source,executable,0755) ||
       !car_md5_file(executable,actual) || strcmp(actual,hash)) return false;
    char package[CAR_UPGRADE_PATH],assets[CAR_UPGRADE_PATH],new_assets[CAR_UPGRADE_PATH];
    if(strlen(source)>=sizeof(package)) return false;
    strcpy(package,source); char *slash=strrchr(package,'/'); if(!slash) return false; *slash=0;
    if(!path_join(assets,package,"assets") || !path_join(new_assets,release,"assets")) return false;
    if(!plain(assets,true)) {
        /* Binary-only Qt packages remain usable when LVGL resources did not change. */
        char base[CAR_UPGRADE_PATH]; strcpy(base,old); slash=strrchr(base,'/'); *slash=0;
        if(!path_join(assets,base,"assets") || !plain(assets,true)) return false;
    }
    if(!tree_copy(assets,new_assets,0644)) return false;
    if(!strcmp(old,a) || !strcmp(old,b)) {
        /* Legacy regular car_A must have an immutable backup before replacing its name. */
        char baseline[CAR_UPGRADE_PATH];
        if(!path_join(baseline,home,"car_baseline") ||
           !car_upgrade_copy_file(old,baseline,0755)) return false;
        strcpy(old,baseline);
    }
    /* Old executable and its cwd/assets stay valid throughout publication. */
    if(!publish_link(old,b) || !car_upgrade_atomic_text(flag,"1\n")) return false;
    *changed=true;
    if(!publish_link(executable,a) || !car_upgrade_atomic_text(flag,"0\n")) return false;
    return car_upgrade_atomic_text(md5,hash);
#endif
}
#endif

bool car_upgrade_install_app(const char *source, const char *home, const char hash[33], bool *changed)
{
    *changed=false;
#ifdef _WIN32
    (void)source; (void)home; (void)hash; return false; /* symlink transaction requires Linux */
#else
    bool installed = install_app(source, home, hash, changed);
    car_upgrade_prune_releases(home);
    return installed;
#endif
}
