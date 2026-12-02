import os

"""Example:
$MacroRequired "SRCDIR" ".."

$Configuration "Debug"
{
    $Compiler
    {
        $AdditionalIncludeDirectories
        [
            $BASE;..\public;..\common
        ]

        $PreprocessorDefinitions
        [
            DEBUG;_DEBUG
        ]
    }

    $Linker
    {
        $AdditionalDependencies
        [
            tier0.lib;vstdlib.lib
        ]
    }
}"""
#FSM
class ReadState(Enum):
    ADVANCE = 0
    READ_TEXT = 1
    READ_DEF_LABEL = 2
    READ_STRING = 3
    READ_STRING_QUOTED = 4

    AUTUMN = 3
    WINTER = 4

class LabelObject():
    def __init__(self):
        self.name = ""
        pass
class StringObject:

def parse_vpc(stringl):
    lobjects = []
    state = ReadState.ADVANCE
    cur_lobject = None
    for i in range(0,len(stringl)):
        char = stringl[i]
        match state:
            case ReadState.ADVANCE:
                if char == '$':
                    cur_lobject = LabelObject()
                    state = ReadState.READ_DEF_LABEL
            case ReadState.READ_DEF_LABEL:
                if char.isspace():
                    lobjects.append(cur_lobject)
                    state = ReadState.ADVANCE
                else:
                    cur_lobject.name+=char
            


            


def parse_vpc_projects():

if __name__ == '__main__':