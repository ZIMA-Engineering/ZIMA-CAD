class ZimaOcct < Formula
  desc "Open CASCADE Technology SDK with ZIMA-CAD's Gauss interval fix"
  homepage "https://www.opencascade.com/"
  url "https://github.com/Open-Cascade-SAS/OCCT/archive/refs/tags/V8_0_1.tar.gz"
  sha256 "0d6913eae4bcc09a3653ceced6dda1aec11c35a1513d4c06762c9b002092c68a"
  license "LGPL-2.1-only" => { with: "OCCT-exception" }

  keg_only "it installs the same headers and libraries as the opencascade formula"

  depends_on "cmake" => :build
  depends_on "ninja" => :build

  # CMake compares this digest against the shared patch in the CAD checkout.
  GAUSS_PATCH_SHA256 = "2f500bc8e2e0346be3c6770351c3ac043d8b1a9da4a904aa4e829f3af45e6863".freeze

  patch do
    url "https://raw.githubusercontent.com/ZIMA-Engineering/ZIMA-CAD/b6afcabaf1eea2a68669cbfed029c2bbdb060c88/tools/dependencies/occt-gauss-large-spans.patch"
    sha256 GAUSS_PATCH_SHA256
  end

  def install
    system "cmake", "-S", ".", "-B", "build", "-G", "Ninja", *std_cmake_args,
                    "-DBUILD_MODULE_Draw=OFF", "-DBUILD_MODULE_Visualization=OFF",
                    "-DUSE_TCL=OFF", "-DUSE_TK=OFF", "-DUSE_TBB=OFF", "-DUSE_FREETYPE=OFF",
                    "-DBUILD_DOC_Overview=OFF", "-DINSTALL_DIR_LAYOUT=Unix",
                    "-DCMAKE_INSTALL_RPATH=@loader_path",
                    "-DCMAKE_OSX_DEPLOYMENT_TARGET=15.0"
    system "cmake", "--build", "build"
    system "cmake", "--install", "build"
    (share/"opencascade/zima-sdk.json").write <<~JSON
      {"version":"#{version}","gauss_large_spans_patch_sha256":"#{GAUSS_PATCH_SHA256}"}
    JSON
    pkgshare.install "LICENSE_LGPL_21.txt", "OCCT_LGPL_EXCEPTION.txt"
  end

  test do
    assert_match GAUSS_PATCH_SHA256, (share/"opencascade/zima-sdk.json").read
    assert_path_exists lib/"libTKernel.dylib"
  end
end
