-----BEGIN PGP SIGNED MESSAGE-----
Hash: SHA512

Format: 3.0 (quilt)
Source: openssl
Binary: openssl, libssl3t64, libcrypto3-udeb, libssl3-udeb, libssl-dev, libssl-doc
Architecture: any all
Version: 3.0.13-0ubuntu3.18
Maintainer: Ubuntu Developers <ubuntu-devel-discuss@lists.ubuntu.com>
Uploaders: Christoph Martin <christoph.martin@uni-mainz.de>, Kurt Roeckx <kurt@roeckx.be>, Sebastian Andrzej Siewior <sebastian@breakpoint.cc>
Homepage: https://www.openssl.org/
Standards-Version: 4.6.2
Vcs-Browser: https://salsa.debian.org/debian/openssl
Vcs-Git: https://salsa.debian.org/debian/openssl.git
Testsuite: autopkgtest
Testsuite-Triggers: perl
Build-Depends: dpkg-dev (>= 1.22.5), debhelper-compat (= 13)
Package-List:
 libcrypto3-udeb udeb debian-installer optional arch=any profile=!noudeb
 libssl-dev deb libdevel optional arch=any
 libssl-doc deb doc optional arch=all
 libssl3-udeb udeb debian-installer optional arch=any profile=!noudeb
 libssl3t64 deb libs optional arch=any
 openssl deb utils optional arch=any
Checksums-Sha1:
 18b985dcd3fc0bab54cc4bfc10fa9a80ce9e345d 15294843 openssl_3.0.13.orig.tar.gz
 a31e2cad5277dd6c4b6adab4a22df05d89b68e31 230764 openssl_3.0.13-0ubuntu3.18.debian.tar.xz
Checksums-Sha256:
 88525753f79d3bec27d2fa7c66aa0b92b3aa9498dafd93d7cfa4b3780cdae313 15294843 openssl_3.0.13.orig.tar.gz
 41357bbeb710374973860b34f260e89d9dbd9a1ba3f46e2e78051562635ef6cd 230764 openssl_3.0.13-0ubuntu3.18.debian.tar.xz
Files:
 c15e53a62711002901d3515ac8b30b86 15294843 openssl_3.0.13.orig.tar.gz
 4976dd18a29105b9c9655a4418136a74 230764 openssl_3.0.13-0ubuntu3.18.debian.tar.xz
Original-Maintainer: Debian OpenSSL Team <pkg-openssl-devel@alioth-lists.debian.net>

-----BEGIN PGP SIGNATURE-----

iQGzBAEBCgAdFiEEkd98mdFcnQdP7vQkuGrtzot7pOcFAmsPXX4ACgkQuGrtzot7
pOeo+QwAqWLQ+3g2UUY1w1i0I66hIS64qNZ3LLMe5XLSJsd4UhrgV56nXF6irqOd
vewIfZJ0UsdN54FxymHVc0Lw2pIx9PKiFn+7t43axK8zZnL/pGNmS+eIWjThDXpj
SFi4JMxloE+8HQ1RvdTcUMPZg9vUcUky4RfznyxF4yo+owy0JtYYIMxnh5DLLXt8
AgjdE0Frz1VPjjqkI5GQv84+NaSqGgxhVQMkCLytEJyY/dgJoUqmOpv4qSne6iJy
aQSywmZngIq/kO0rM9zS3N+gLzQeSmI87A9uQUBSvHY8FHIaX+4hnCUyye6rknkF
1ztUuvGxxU/BUxsN14qIEAtGl5VU0M80krZ+G+vddK8nyvtmadI3k6q4t5rsv+nG
yYtzOIU2RcYATwRbmimREmDzUCgIyCOjyAN75yAykQhQVI5CbryiSU05HMRoPFRi
pMkMUnQn1HpXGYuf9RjVGhp7DDX6NwEezrGZL/pUeIqq/vNsWyZHy5k+alknP4AE
hPpNIPuR
=T1dU
-----END PGP SIGNATURE-----
