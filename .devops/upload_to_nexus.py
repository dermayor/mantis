#!/usr/bin/env python3

import os
from glob import glob
import requests
from argparse import ArgumentParser


def main():
    parser = ArgumentParser("upload_to_nexus")
    parser.add_argument("-r", "--repository-url", help="URL of the nexus repository", default=os.getenv("NEXUS_REPO", ""))
    parser.add_argument("-u", "--username", help="Username", default=os.getenv("CI_KERNELS_USER", ""))
    parser.add_argument("-p", "--password", help="Password", default=os.getenv("CI_KERNELS_PASSWORD", ""))

    args = parser.parse_args()

    if args.repository_url == "":
        raise parser.error("Repository URL cannot be empty")
    if args.username == "":
        raise parser.error("Username cannot be empty")
    if args.password == "":
        raise parser.error("Password cannot be empty")

    for deb_fn in glob("build/*.deb"):
        if not os.path.isfile(deb_fn):
            continue

        print(f"Uploading {deb_fn}")
        with open(deb_fn, 'rb') as f:
            result = requests.post(
                url=args.repository_url,
                data=f,
                auth=(args.username, args.password),
                headers={'Content-Type': 'application/vnd.debian.binary-package' }
            )

            print(f"Result: {result.status_code}")
            print(result.text)


if __name__ == "__main__":
    main()