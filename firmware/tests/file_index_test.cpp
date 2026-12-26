// SPDX-License-Identifier: Apache-2.0
#include <dirent.h>
#include <cerrno>
#include <cstring>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

// Inject failures at the POSIX boundary without a second implementation
// of FileService. Artificial entries stand for damaged directory records.
static int fail_at = -1, seen = 0;
static unsigned extra = 0, left = 0;
static DIR *open_fixture(const char *path) {
  left = extra;
  seen = 0;
  return ::opendir(path);
}
static dirent *next_fixture(DIR *dir) {
  if (seen == fail_at) { errno = EIO; return nullptr; }
  if (left) {
    --left;
    static dirent name{};
    strcpy(name.d_name,"00000002.SIG");
    return &name;
  }
  auto e = ::readdir(dir);
  if (e && strcmp(e->d_name,".") && strcmp(e->d_name,"..")) ++seen;
  return e;
}
#define opendir open_fixture
#define readdir next_fixture
#include "core/pikoo_files.cpp"
#undef readdir
#undef opendir
#include "pikoo_photo_check.hpp"

using namespace pikoo;
namespace fs = std::filesystem;
int main(int argc,char **argv) {
  assert(argc == 2);
  std::string root = std::string(argv[1])+"/index-card";
  FileService::Key k{1};
  auto online=[] { return true; };
  FileService d(root,k,online);
  assert(d.begin());
  FileEntry photo;
  photo.kind=FileKind::Photo;
  photo.width=640;
  photo.height=480;
  photo.title="fixture";
  const std::string body="\xff\xd8" "photo" "\xff\xd9";
  assert(d.save(photo,body));
  // Fail the first status check after JPEG publication. Reconciliation
  // reads only the exact signed item, without replaying a write on remount.
  {
    const auto base=std::string(argv[1])+"/ambiguous";
    FileEntry pending=photo;
    pending.id=0;
    pending.seal.clear();
    FileService cut(base,k,[&] {return !fs::exists(base+"/PHOTOS/00000001.JPG");});
    assert(cut.begin() && !cut.save(pending,body));
    assert(!strcmp(cut.error(),"commit_unknown"));
    PhotoCheck verify;
    verify.remember(71,pending);
    FileService remount(base,k,online);
    assert(remount.begin());
    assert(verify.check(72,remount)==PhotoCheck::Skip);
    assert(verify.check(71,remount)==PhotoCheck::Verified);
    assert(verify.check(71,remount)==PhotoCheck::Skip && remount.names()==1);
    verify.remember(71,pending);
    std::ofstream(base+"/PHOTOS/00000001.JPG")<<"other";
    assert(verify.check(71,remount)==PhotoCheck::Missing);
    assert(!fs::exists(base+"/PHOTOS/00000002.JPG"));
  }
  std::ofstream(root+"/META/00000002.SIG")<<"bad";
  std::vector<FileEntry> entries;
  unsigned count=0;
  for (int i : {0,1,2}) {
    fail_at=i;
    assert(!d.begin() && !strcmp(d.error(),"index_io"));
    fail_at=-1;
    assert(d.begin());
    fail_at=i;
    assert(!d.list(true,0,entries,count) && !strcmp(d.error(),"index_io"));
    fail_at=-1;
    assert(d.list(true,0,entries,count) && count==1 && entries.front().seal==photo.seal);
  }
  for (unsigned n : {32767u,32768u,32769u,FileService::MaxNames,FileService::MaxNames+1}) {
    extra=n-2;
    assert(d.begin() && d.names()==n);
    assert(d.list(true,0,entries,count) && count==1 && entries.front().seal==photo.seal);
    if (n>=FileService::MaxNames) {
      FileEntry another=photo;
      assert(!d.save(another,body) && !strcmp(d.error(),"index_full"));
    }
  }
  extra=FileService::MaxNames-3;
  assert(d.begin() && d.save(photo,body));
  assert(d.begin() && d.list(true,0,entries,count) && count==2 &&
         entries.front().seal==photo.seal && d.names()==FileService::MaxNames);
  extra=0;

  root+="-interrupted";
  auto meta=root+"/META/00000001.SIG", image=root+"/PHOTOS/00000001.JPG";
  FileService card(root,k,[&] { return !fs::exists(meta); });
  assert(card.begin() && !card.save(photo,body) && !fs::exists(image));
  FileService back(root,k,online);
  assert(back.begin() && back.list(true,0,entries,count) && !count);
  std::ofstream(root+"/PHOTOS/00000009.JPG")<<"untrusted";
  unsigned tmp=0, orphan=0;
  assert(back.inspect(tmp,orphan) && tmp==1 && orphan==1);
  FileService foreign(root,FileService::Key{2},online);
  assert(foreign.begin() && !foreign.finish(1));
  std::ofstream(image+".TMP")<<"tampered";
  assert(!back.finish(1) && !back.finish(9));
  std::ofstream(image+".TMP")<<body;
  fs::rename(meta,meta+".TMP"); // also exercise the cut before publishing either file
  assert(back.begin() && back.finish(1) && !back.finish(1));
  std::string bytes;
  assert(back.begin() && back.list(true,0,entries,count) && count==1 &&
         back.read(entries.front(),bytes) && bytes==body);
  assert(back.inspect(tmp,orphan) && !tmp && orphan==1);
  std::cout<<"PASS: interrupted directory scans, bounded windows, signed recovery and foreign files\n";
}
