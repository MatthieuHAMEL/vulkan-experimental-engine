#!/usr/bin/perl
use strict;
use warnings;

# personal build script that takes a recent gcc&cmake ...
# 26/08/23 : switched from GCC 15.2 to GCC 16.2 and CMAKE 4.1.2 to CMAKE 4.4.2
my $proj_path = "/home/matou/Documents/MatHub/vulkan/proj1"; # for now
#$ENV{PATH} = $proj_path . "/cmake-4.1.2-linux-x86_64/bin:$ENV{PATH}";
$ENV{PATH} = $proj_path . "/opt/gcc-16.2/bin:$ENV{PATH}";
$ENV{PATH} = "/opt/cmake-4.4.2-linux-x86_64/bin:$ENV{PATH}";
$ENV{LANG} = "en"; # I want compiler messages in english


my $build_type;
my $builddocs = "";
if (@ARGV)
{
  if ($ARGV[0] eq '-g') {
    $build_type = 'Debug';
  }
  elsif ($ARGV[0] eq '-r') {
    $build_type = 'Release';
  }
  elsif ($ARGV[0] eq '-d') {
    $builddocs = "-DBUILD_DOCS=on";
  }
  else {
    die "Usage: $0 [-g | -r]\n".
        "  -g : configure + build in Debug\n".
        "  -r : configure + build in Release\n".
        "  -d : configure + build Documentation\n".
        "  (no option): build using existing configuration\n";
  }
}

my $build_dir = "$proj_path/build";
my $configure_cmd = "cmake -G Ninja -S \"$proj_path\" -B \"$build_dir\" $builddocs";

# Only override CMAKE_BUILD_TYPE when -g or -r is used
if (defined $build_type) {
  $configure_cmd .= " -DCMAKE_BUILD_TYPE=$build_type";
}

# 1. Configure
my $ret = system($configure_cmd);
if ($ret != 0) {
  die "CMake configuration failed (exit code ".($ret >> 8).")\n";
}

# 2. Build
my $buildcmd = "cmake --build \"$build_dir\"";
if (! ($builddocs eq "")) {
  $buildcmd .= " --target docs";
}
$ret = system($buildcmd);
if ($ret != 0) {
  die "Build failed (exit code ".($ret >> 8).")\n";
}

exit 0;
