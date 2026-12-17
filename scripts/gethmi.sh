#!/bin/sh
PROJECT=$(dirname "$(dirname "$(readlink -f $0)")")
svn co https://code.haoss.ru/hmi/trunc $PROJECT/src/modules/hmi/web
