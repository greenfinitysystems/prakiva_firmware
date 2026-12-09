"""No device access: integration-client polling and secret transport contract."""
import unittest
from unittest.mock import patch
from prakiva_auth_client import authenticate

class AuthenticationClientTest(unittest.TestCase):
    def test_polling(self):
        calls=[]
        def api(op,**fields):
            calls.append((op,fields))
            return {'authenticated':True} if len(calls)==3 else {'authentication_pending':True,'authentication_id':'a'*32}
        with patch('prakiva_auth_client.time.sleep'):
            self.assertTrue(authenticate(api,user_id='owner',password='test password')['authenticated'])
        self.assertEqual(calls[0],('authenticate_owner',{'user_id':'owner','password':'test password'}))
        self.assertEqual(calls[1:], [('get_authentication_result',{'authentication_id':'a'*32})]*2)
    def test_invalid_response(self):
        with self.assertRaises(RuntimeError):authenticate(lambda *a,**k:{},user_id='owner',password='test password')
    def test_timeout(self):
        with patch('prakiva_auth_client.time.monotonic',side_effect=[0,61]),self.assertRaises(RuntimeError):
            authenticate(lambda *a,**k:{'authentication_pending':True,'authentication_id':'a'*32},user_id='owner',password='test password')

if __name__=='__main__':unittest.main()
