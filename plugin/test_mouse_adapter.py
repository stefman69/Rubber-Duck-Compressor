import unittest,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent.parent))
from Tools.PatchMouse import patch_text
class MouseAdapter(unittest.TestCase):
    def test_old_and_new(self):
        h='struct IMouseMod\n{\n  bool L, R, S, C, A;\n};'
        for existing in ('','\n    case WM_MBUTTONDOWN:'):
            s='''inline IMouseInfo IGraphicsWin::GetMouseInfo(LPARAM lParam, WPARAM wParam){ IMouseInfo info; return info; }
            case WM_RBUTTONDOWN:
            case WM_LBUTTONDOWN:'''+existing+'''
            { capture(); }
            case WM_MOUSEMOVE: { if (!(wParam & (MK_LBUTTON | MK_RBUTTON))){} }
            case WM_MOUSEHOVER: break;
            case WM_LBUTTONUP:
            case WM_RBUTTONUP: { release(); }
            '''
            a,b=patch_text(h,s);self.assertIn('bool M = false;',a);self.assertIn('info.ms.M = (wParam & MK_MBUTTON) != 0;',b)
            for k in ('DOWN','UP'): self.assertEqual(b.count('case WM_MBUTTON'+k+':'),1)
            self.assertIn('MK_LBUTTON | MK_RBUTTON | MK_MBUTTON',b);self.assertEqual(patch_text(a,b),(a,b))
if __name__=='__main__':unittest.main()
