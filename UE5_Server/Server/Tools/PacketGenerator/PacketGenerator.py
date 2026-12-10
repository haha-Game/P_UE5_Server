import argparse
import sys
from pathlib import Path
import jinja2
import ProtoParser


def main():

    base_dir = (
        Path(sys.executable).resolve().parent if getattr(sys, "frozen", False) else Path(__file__).resolve().parent
    )
    default_proto = base_dir / "Protocol.proto"
    if not default_proto.exists():
        default_proto = base_dir.parents[1] / "Common/protoc-21.12-win64/bin/Protocol.proto"
    arg_parser = argparse.ArgumentParser(description="PacketGenerator")
    arg_parser.add_argument("--path", type=str, default=str(default_proto), help="proto path")
    arg_parser.add_argument("--output", type=str, default="TestPacketHandler", help="output file")
    arg_parser.add_argument("--recv", type=str, default="C_", help="recv convention")
    arg_parser.add_argument("--send", type=str, default="S_", help="send convention")
    args = arg_parser.parse_args()

    parser = ProtoParser.ProtoParser(1000, args.recv, args.send)
    parser.parse_proto(args.path)
    template_dir = base_dir / "Templates"
    if not template_dir.exists():
        template_dir = Path(__file__).resolve().parent / "Templates"
    file_loader = jinja2.FileSystemLoader(str(template_dir))
    env = jinja2.Environment(loader=file_loader)

    template = env.get_template("PacketHandler.h")
    output = template.render(parser=parser, output=args.output)

    f = open(args.output + ".h", "w+")
    f.write(output)
    f.close()

    print(output)
    return


if __name__ == "__main__":
    main()
